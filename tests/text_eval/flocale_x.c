/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2 or later.
 * Evaluation only: call the configured production Flocale implementation. */
#include "config.h"
#include "libs/flocale_font_types.h"
#include "libs/PictureBase.h"
#include "libs/font_text.h"
#include "libs/safemalloc.h"
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CASES_MAX 64
#define BYTES_MAX 65536
#define ATLAS_WIDTH 1024
#define ATLAS_HEIGHT 2048

struct flocale_case
{
	char id[64];
	unsigned char *text;
	size_t bytes, scalars, last_scalar;
	bool valid;
};

static unsigned flocale_x_errors;

static int on_x_error(Display *display, XErrorEvent *error)
{
	(void)display;
	flocale_x_errors++;
	fprintf(stderr, "Flocale probe X error %u request %u\n",
		error->error_code, error->request_code);
	return 0;
}

static void invalid(const char *what)
{
	fprintf(stderr, "flocale probe: %s\n", what);
	exit(2);
}

static unsigned long number(const char *text, unsigned long max)
{
	char *end;
	unsigned long value;

	if (text == NULL || text[0] < '0' || text[0] > '9')
		invalid("invalid integer");
	errno = 0;
	value = strtoul(text, &end, 10);
	if (errno || *end || value > max)
		invalid("integer outside bound");
	return value;
}

static int hex_digit(unsigned char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static size_t load_cases(const char *path, struct flocale_case *cases)
{
	FILE *file = fopen(path, "r");
	char line[BYTES_MAX + 2];
	size_t count = 0, source_bytes = 0, decoded_bytes = 0;

	if (file == NULL) invalid("cannot open workload");
	while (fgets(line, sizeof(line), file))
	{
		char *fields[7], *save = NULL, *part;
		size_t n = strlen(line), nf = 0, unit, repeat;
		struct flocale_case *item;

		if (n > BYTES_MAX - source_bytes || !strchr(line, '\n'))
			invalid("workload exceeds source bound or lacks newline");
		source_bytes += n;
		if (line[0] == '#' || line[0] == '\n') continue;
		if (count == CASES_MAX) invalid("too many cases");
		for (part = strtok_r(line, "\t\r\n", &save); part;
		     part = strtok_r(NULL, "\t\r\n", &save))
		{
			if (nf == 7) invalid("too many workload fields");
			fields[nf++] = part;
		}
		if (nf != 7) invalid("workload requires seven fields");
		item = &cases[count++];
		if (!*fields[0] || strlen(fields[0]) >= sizeof(item->id))
			invalid("case identifier bound");
		for (part = fields[0]; *part; part++)
			if (!((*part >= 'a' && *part <= 'z') || *part == '-' ||
			    (*part >= '0' && *part <= '9')))
				invalid("invalid identifier");
		for (size_t i = 0; i + 1 < count; i++)
			if (!strcmp(cases[i].id, fields[0]))
				invalid("duplicate case identifier");
		strcpy(item->id, fields[0]);
		n = strlen(fields[1]);
		if (!n || n % 2) invalid("invalid hexadecimal field");
		unit = n / 2;
		repeat = number(fields[2], BYTES_MAX);
		if (!repeat || unit > (BYTES_MAX - decoded_bytes) / repeat)
			invalid("decoded workload exceeds bound");
		item->bytes = unit * repeat;
		decoded_bytes += item->bytes;
		item->text = fxcalloc(item->bytes + 1, 1);
		for (size_t i = 0; i < unit; i++)
		{
			int hi = hex_digit(fields[1][2 * i]);
			int lo = hex_digit(fields[1][2 * i + 1]);
			if (hi < 0 || lo < 0 || (hi == 0 && lo == 0))
				invalid("invalid hex or embedded NUL");
			item->text[i] = (unsigned char)((hi << 4) | lo);
		}
		for (size_t i = 1; i < repeat; i++)
			memcpy(item->text + unit * i, item->text, unit);
		item->valid = true;
		for (size_t offset = 0; offset < item->bytes;)
		{
			uint32_t scalar;
			size_t used = font_text_utf8(item->text + offset,
				item->bytes - offset, &scalar);
			if (used == 1 && scalar == 0xfffd) item->valid = false;
			item->last_scalar = offset;
			item->scalars++;
			offset += used;
		}
		if (number(fields[3], BYTES_MAX) != item->scalars ||
		    number(fields[5], 1) != item->valid)
			invalid("scalar/validity expectation mismatch");
		/* Validate oracle syntax without claiming a grapheme algorithm. */
		if (!strcmp(fields[4], "-1"))
		{
			if (item->valid || strcmp(fields[6], "-"))
				invalid("invalid unknown-boundary oracle");
		}
		else
		{
			unsigned long expected = number(fields[4], BYTES_MAX);
			unsigned long previous = 0, offset = 0, boundaries = 0;
			char *boundary_save = NULL;
			for (part = strtok_r(fields[6], ",", &boundary_save); part;
			     part = strtok_r(NULL, ",", &boundary_save))
			{
				offset = number(part, item->bytes);
				if ((!boundaries && offset != 0) ||
				    (boundaries && offset <= previous))
					invalid("boundary order");
				previous = offset;
				boundaries++;
			}
			if (boundaries != expected + 1 || offset != item->bytes)
				invalid("boundary oracle extent");
		}
	}
	if (ferror(file) || !count) invalid("empty or unreadable workload");
	fclose(file);
	return count;
}

static uint64_t now_ns(void)
{
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
		invalid("monotonic clock unavailable");
	return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static uint64_t row_pixels(XImage *image, int y, int height,
	unsigned long background, unsigned long *ink)
{
	uint64_t hash = UINT64_C(14695981039346656037);
	*ink = 0;
	for (int row = y; row < y + height; row++)
		for (int col = 0; col < image->width; col++)
		{
			unsigned long pixel = XGetPixel(image, col, row);
			*ink += pixel != background;
			/* Numeric pixel hashing is an observation, not a portable PNG. */
			hash ^= (uint64_t)pixel;
			hash *= UINT64_C(1099511628211);
		}
	return hash;
}

static unsigned char channel(unsigned long pixel, unsigned long mask)
{
	unsigned shift = 0;
	if (!mask) return 0;
	while (!(mask & 1)) { mask >>= 1; shift++; }
	return (unsigned char)(((pixel >> shift) & mask) * 255 / mask);
}

static bool write_atlas(const char *path, XImage *image)
{
	FILE *file = fopen(path, "wbx");
	bool ok = file != NULL;
	if (!ok) return false;
	ok = fprintf(file, "P6\n%d %d\n255\n", image->width,
		image->height) > 0;
	for (int y = 0; ok && y < image->height; y++)
		for (int x = 0; ok && x < image->width; x++)
		{
			unsigned long pixel = XGetPixel(image, x, y);
			unsigned char rgb[] = {channel(pixel, image->red_mask),
				channel(pixel, image->green_mask),
				channel(pixel, image->blue_mask)};
			ok = fwrite(rgb, 1, sizeof(rgb), file) == sizeof(rgb);
		}
	if (fclose(file) != 0) ok = false;
	return ok;
}

int main(int argc, char **argv)
{
	const char *workload = NULL, *out = NULL;
	char *description = "xft:DejaVu Sans:size=12";
	unsigned scale = 100;
	struct flocale_case *cases = fxcalloc(CASES_MAX, sizeof(*cases));
	Display *display;
	FlocaleFont *font;
	XGCValues values = {0};
	XImage *image;
	uint64_t widths[CASES_MAX] = {0}, draws[CASES_MAX] = {0};
	int pixels[CASES_MAX] = {0}, deleted[CASES_MAX] = {0};
	size_t count;
	int screen, row_height, height;
	unsigned long gc_mask = GCForeground | GCBackground;

	for (int i = 1; i < argc; i += 2)
	{
		if (i + 1 == argc) invalid("missing option value");
		if (!strcmp(argv[i], "--workload")) workload = argv[i + 1];
		else if (!strcmp(argv[i], "--font")) description = argv[i + 1];
		else if (!strcmp(argv[i], "--out")) out = argv[i + 1];
		else if (!strcmp(argv[i], "--scale"))
		{
			scale = (unsigned)number(argv[i + 1], 200);
			if (scale != 100 && scale != 200) invalid("scale is 100/200");
		}
		else invalid("unknown option");
	}
	if (!workload || !out) invalid("workload and out are required");
	if (!*description || strnlen(description, 4097) > 4096)
		invalid("font description exceeds bound");
	count = load_cases(workload, cases);
	FlocaleInit(LC_CTYPE, "", "", "text-flocale-eval");
	display = XOpenDisplay(NULL);
	if (!display) return 77;
	XSetErrorHandler(on_x_error);
	PictureInitCMap(display);
	screen = DefaultScreen(display);
	font = FlocaleLoadFontAtScale(display, description, "text-flocale-eval",
		(monitor_scale_factor){scale / 25}, 1);
	if (!font || font->height <= 0) return 77;
	if (font->height > ATLAS_HEIGHT / 2 - 6)
		invalid("font height exceeds atlas bound");
	row_height = 2 * (font->height + 6);
	if (row_height > ATLAS_HEIGHT / (int)count)
		invalid("font/case atlas exceeds 2048 pixel height");
	height = row_height * (int)count;
	Window window = XCreateSimpleWindow(display, RootWindow(display, screen),
		0, 0, ATLAS_WIDTH, height, 0, BlackPixel(display, screen),
		BlackPixel(display, screen));
	XMapWindow(display, window);
	values.foreground = WhitePixel(display, screen);
	values.background = BlackPixel(display, screen);
	if (font->font) { values.font = font->font->fid; gc_mask |= GCFont; }
	GC gc = XCreateGC(display, window, gc_mask, &values);
	XSync(display, False);
	for (size_t i = 0; i < count; i++)
	{
		struct flocale_case *item = &cases[i];
		if (!item->valid) continue;
		uint64_t begin = now_ns();
		pixels[i] = FlocaleTextWidth(font, (char *)item->text, item->bytes);
		deleted[i] = FlocaleTextWidth(font, (char *)item->text,
			item->last_scalar);
		widths[i] = now_ns() - begin;
		FlocaleWinString string = {.str = (char *)item->text, .gc = gc,
			.win = window, .x = 8,
			.y = (int)i * row_height + 3 + font->ascent,
			.len = (int)item->bytes};
		XRectangle clip = {0, (short)(i * row_height), ATLAS_WIDTH,
			(unsigned short)(row_height / 2)};
		begin = now_ns();
		if (!flocale_draw_string_clipped(display, font, &string,
		    FWS_HAVE_LENGTH, clip)) invalid("draw refused");
		string.y += row_height / 2;
		string.len = (int)item->last_scalar;
		clip.y += row_height / 2;
		if (!flocale_draw_string_clipped(display, font, &string,
		    FWS_HAVE_LENGTH, clip)) invalid("delete-state draw refused");
		XSync(display, False);
		draws[i] = now_ns() - begin;
	}
	image = XGetImage(display, window, 0, 0, ATLAS_WIDTH, height,
		AllPlanes, ZPixmap);
	if (!image || !write_atlas(out, image)) invalid("atlas write failed");
	for (size_t i = 0; i < count; i++)
	{
		if (!cases[i].valid)
		{
			printf("{\"type\":\"case\",\"id\":\"%s\",\"bytes\":%zu,"
				"\"scalars\":%zu,\"valid_utf8\":false,\"drawn\":false,"
				"\"width_px\":null,\"graphemes\":null,"
				"\"missing_glyphs\":null,"
				"\"reason\":\"invalid UTF-8 not submitted to drawing\"}\n",
				cases[i].id, cases[i].bytes, cases[i].scalars);
			continue;
		}
		unsigned long ink;
		uint64_t hash = row_pixels(image, (int)i * row_height,
			row_height, BlackPixel(display, screen), &ink);
		printf("{\"type\":\"case\",\"id\":\"%s\",\"bytes\":%zu,"
			"\"scalars\":%zu,\"valid_utf8\":%s,\"drawn\":%s,"
			"\"width_px\":%d,\"scalar_delete_width_px\":%d,"
			"\"scalar_delete_byte\":%zu,\"width_wall_ns\":%" PRIu64 ","
			"\"draw_sync_wall_ns\":%" PRIu64 ",\"ink_pixels\":%lu,"
			"\"pixel_hash\":\"%016" PRIx64 "\",\"row_y\":%zu,"
			"\"row_height\":%d,\"graphemes\":null,"
			"\"glyphs\":null,\"missing_glyphs\":null,"
			"\"fallbacks\":null,\"hit_testing\":null}\n",
			cases[i].id, cases[i].bytes, cases[i].scalars,
			cases[i].valid ? "true" : "false",
			cases[i].valid ? "true" : "false", pixels[i], deleted[i],
			cases[i].last_scalar, widths[i], draws[i], ink, hash,
			i * (size_t)row_height, row_height);
	}
	printf("{\"type\":\"summary\",\"font_name_hex\":\"");
	/* The source descriptor can contain quotes or legacy bytes. Preserve
	 * bounded actual name bytes rather than printing an unsafe JSON string. */
	size_t name_bytes = font->name ? strnlen(font->name, 257) : 0;
	for (size_t i = 0; i < name_bytes && i < 256; i++)
		printf("%02x", (unsigned char)font->name[i]);
	printf("\",\"font_name_truncated\":%s,\"scale_quarters\":%u,",
		name_bytes > 256 ? "true" : "false", font->scale_quarters);
	printf("\"backend\":\"%s\",\"scale\":%u,"
		"\"height\":%d,\"ascent\":%d,\"descent\":%d,\"cases\":%zu,"
		"\"x_errors\":%u,\"atlas_width\":%d,\"atlas_height\":%d,"
		"\"scope\":\"production Flocale width/draw; scalar deletion model, "
		"not an editor, grapheme engine or equivalent layout benchmark; "
		"timers cover original+scalar-delete width/draw pairs\"}\n",
		font->fftf.fftfont[0] ? "xft" : font->fontset ? "fontset" : "core",
		scale, font->height, font->ascent, font->descent, count,
		flocale_x_errors, ATLAS_WIDTH, height);
	XDestroyImage(image);
	XFreeGC(display, gc);
	XDestroyWindow(display, window);
	FlocaleUnloadFont(display, font);
	XSync(display, False);
	XCloseDisplay(display);
	FftFini();
	for (size_t i = 0; i < count; i++) free(cases[i].text);
	free(cases);
	return flocale_x_errors ? 1 : 0;
}
