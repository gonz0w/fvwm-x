/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2 or later.
 * Standalone retained-layout candidate; no Form/XIM ownership is simulated. */
#include "config.h"
#include "shaped_run.h"
#include <X11/Xutil.h>
#include <pango/pangofc-font.h>
#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ATLAS_WIDTH 1024
#define ATLAS_HEIGHT 2048
#define ROW_HEIGHT 76
#define CONTENT_HEIGHT (ROW_HEIGHT - 12)
#define CASE_LIMIT 18

_Static_assert(ATLAS_WIDTH * ATLAS_HEIGHT * 3 + 17 <= 8 * 1024 * 1024,
	"atlas exceeds retained-output limit");

struct input_case
{
	char id[48];
	unsigned char text[SHAPED_RUN_LIMIT + 1];
	size_t bytes;
	int scalars;
	bool valid;
};

struct scene
{
	Display *display;
	Pixmap atlas;
	GC gc;
	XftDraw *draw;
	XftColor foreground, background;
	PangoContext *context;
	const char *font, *theme, *fg, *bg;
	int screen, size, width;
	int export_depth;
	unsigned long export_masks[3];
	char font_map_type[64];
	bool foreground_allocated, background_allocated;
};

static unsigned shaped_x_errors;
static struct scene *shaped_owned_scene;
static struct shaped_run *shaped_owned_run;

static void cleanup(void)
{
	struct scene *s = shaped_owned_scene;
	shaped_run_free(shaped_owned_run);
	shaped_owned_run = NULL;
	if (!s || !s->display) return;
	if (s->draw) XftDrawDestroy(s->draw);
	if (s->gc) XFreeGC(s->display, s->gc);
	if (s->atlas) XFreePixmap(s->display, s->atlas);
	if (s->foreground_allocated)
		XftColorFree(s->display, DefaultVisual(s->display, s->screen),
			DefaultColormap(s->display, s->screen), &s->foreground);
	if (s->background_allocated)
		XftColorFree(s->display, DefaultVisual(s->display, s->screen),
			DefaultColormap(s->display, s->screen), &s->background);
	if (s->context) g_object_unref(s->context);
	pango_xft_shutdown_display(s->display, s->screen);
	XSync(s->display, False);
	XCloseDisplay(s->display);
	s->display = NULL;
	FcFini();
}

static void require(bool condition, const char *message)
{
	if (condition) return;
	fprintf(stderr, "shaped-run probe: %s\n", message);
	exit(2);
}

static double seconds(void)
{
	struct timespec now;
	require(clock_gettime(CLOCK_MONOTONIC, &now) == 0, "clock failure");
	return now.tv_sec + now.tv_nsec / 1e9;
}

static int number(const char *text, int low, int high)
{
	char *end;
	long value;
	errno = 0;
	value = strtol(text, &end, 10);
	require(!errno && *text && !*end && value >= low && value <= high,
		"integer outside protocol bound");
	return (int)value;
}

static void json_string(const char *text)
{
	putchar('"');
	for (const unsigned char *p = (const unsigned char *)text; *p; p++)
	{
		if (*p == '"' || *p == '\\') putchar('\\');
		if (*p < 32) printf("\\u%04x", *p); else putchar(*p);
	}
	putchar('"');
}

static void hex(const unsigned char *text, size_t bytes)
{
	putchar('"');
	for (size_t i = 0; i < bytes; i++) printf("%02x", text[i]);
	putchar('"');
}

static int digit(unsigned char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static void load_cases(const char *path, struct input_case *cases)
{
	FILE *file = fopen(path, "r");
	char line[32768];
	size_t count = 0, source_bytes = 0, decoded_bytes = 0;
	require(file != NULL, "cannot open workload");
	while (fgets(line, sizeof(line), file))
	{
		char *fields[7], *part, *save = NULL;
		size_t nf = 0, length = strlen(line), unit, repeat;
		struct input_case *item;
		require(length <= 65536 - source_bytes && strchr(line, '\n'),
			"workload source limit/newline");
		source_bytes += length;
		if (*line == '#' || *line == '\n') continue;
		require(count < CASE_LIMIT, "too many cases");
		for (part = strtok_r(line, "\t\r\n", &save); part;
		     part = strtok_r(NULL, "\t\r\n", &save))
		{
			require(nf < 7, "too many fields");
			fields[nf++] = part;
		}
		require(nf == 7, "expected seven workload fields");
		item = &cases[count];
		require(*fields[0] && strlen(fields[0]) < sizeof(item->id),
			"identifier bound");
		for (part = fields[0]; *part; part++)
			require((*part >= 'a' && *part <= 'z') || *part == '-' ||
				(*part >= '0' && *part <= '9'), "invalid identifier");
		for (size_t i = 0; i < count; i++)
			require(strcmp(cases[i].id, fields[0]) != 0, "duplicate id");
		strcpy(item->id, fields[0]);
		unit = strlen(fields[1]);
		require(unit && unit % 2 == 0, "invalid hexadecimal text");
		unit /= 2;
		repeat = (size_t)number(fields[2], 1, SHAPED_RUN_LIMIT);
		require(unit <= SHAPED_RUN_LIMIT / repeat, "text byte limit");
		item->bytes = unit * repeat;
		require(item->bytes <= 65536 - decoded_bytes, "total byte limit");
		decoded_bytes += item->bytes;
		for (size_t i = 0; i < unit; i++)
		{
			int hi = digit(fields[1][2 * i]);
			int lo = digit(fields[1][2 * i + 1]);
			require(hi >= 0 && lo >= 0, "invalid hexadecimal digit");
			item->text[i] = (unsigned char)((hi << 4) | lo);
		}
		for (size_t i = 1; i < repeat; i++)
			memcpy(item->text + unit * i, item->text, unit);
		item->scalars = number(fields[3], 0, SHAPED_RUN_LIMIT);
		(void)number(fields[4], -1, SHAPED_RUN_LIMIT);
		item->valid = number(fields[5], 0, 1);
		require(shaped_run_valid(item->text, item->bytes) == item->valid,
			"workload validity expectation");
		count++;
	}
	require(!ferror(file) && count == CASE_LIMIT, "expected frozen18 cases");
	require(fclose(file) == 0, "workload close failure");
}

static void position_json(struct shaped_position p)
{
	printf("{\"byte_index\":%d,\"trailing_chars\":%d,\"byte_offset\":%zu,"
		"\"inside\":%s,\"edge\":%d}", p.byte_index, p.trailing_chars,
		p.byte_offset, p.inside ? "true" : "false", p.edge);
}

static int on_x_error(Display *display, XErrorEvent *error)
{
	(void)display;
	shaped_x_errors++;
	fprintf(stderr, "shaped-run X error %u request %u\n",
		error->error_code, error->request_code);
	return 0;
}

static void draw(struct scene *scene, struct shaped_run *run, int col, int row)
{
	XRectangle clip = {(short)(16 + col * 336), (short)(row * ROW_HEIGHT),
		304, ROW_HEIGHT - 8};
	XftDrawSetClipRectangles(scene->draw, 0, 0, &clip, 1);
	shaped_run_draw(run, scene->draw, &scene->foreground, clip.x, clip.y + 4);
}

static void fonts_json(struct shaped_run *run)
{
	char seen[32][1024];
	size_t count = 0;
	PangoLayoutIter *iter = pango_layout_get_iter(shaped_run_layout(run));
	printf("[");
	do
	{
		PangoLayoutRun *item = pango_layout_iter_get_run_readonly(iter);
		FcChar8 *file = NULL;
		bool duplicate = false;
		if (!item || !PANGO_IS_FC_FONT(item->item->analysis.font)) continue;
		require(FcPatternGetString(pango_fc_font_get_pattern(
			PANGO_FC_FONT(item->item->analysis.font)), FC_FILE, 0, &file)
			== FcResultMatch, "font has no observed file");
		require(strlen((char *)file) < sizeof(seen[0]), "font path bound");
		for (size_t i = 0; i < count; i++)
			if (!strcmp(seen[i], (char *)file)) duplicate = true;
		if (duplicate) continue;
		require(count < 32, "font count bound");
		if (count) putchar(',');
		strcpy(seen[count++], (char *)file);
		json_string((char *)file);
	} while (pango_layout_iter_next_run(iter));
	pango_layout_iter_free(iter);
	printf("]");
}

static void case_json(struct scene *scene, struct input_case *item, int row)
{
	double start = seconds(), prepared, hit_start, hit_done, draw_start, draw_done;
	struct shaped_run *run = shaped_run_new(scene->context, scene->font,
		scene->size, item->text, item->bytes);
	struct shaped_position position, hit;
	PangoLayout *retained;
	PangoRectangle strong, weak;
	int width, height, wrap_height, ellipsis_height, lines, line, line_x;
	size_t carets = 0;
	bool bidi_decrease = false;
	shaped_owned_run = run;
	printf("{\"type\":\"case\",\"id\":"); json_string(item->id);
	printf(",\"input_hex\":"); hex(item->text, item->bytes);
	printf(",\"bytes\":%zu,\"valid\":%s,\"drawn\":%s", item->bytes,
		item->valid ? "true" : "false", run ? "true" : "false");
	if (!item->valid)
	{
		require(run == NULL, "malformed text was admitted");
		printf(",\"rejected\":true}\n"); return;
	}
	require(run != NULL && shaped_run_scalars(run) == (size_t)item->scalars,
		"valid layout/scalar count");
	retained = shaped_run_layout(run);
	pango_layout_get_pixel_size(shaped_run_layout(run), &width, &height);
	prepared = seconds();
	printf(",\"scalars\":%zu,\"boundaries\":[", shaped_run_scalars(run));
	for (size_t i = 0; i <= item->bytes; i++)
		if (shaped_run_boundary(run, i))
		{
			if (carets++) putchar(',');
			printf("%zu", i);
		}
	printf("],\"carets\":%zu,\"unknown_glyphs\":%d,\"font_files\":",
		carets, pango_layout_get_unknown_glyphs_count(shaped_run_layout(run)));
	fonts_json(run);
	hit_start = seconds();
	require(shaped_run_position(run, strcmp(item->id, "ascii") ? 0 : 1,
		&position), "initial cursor");
	require(shaped_run_cursor(run, position, &strong, &weak, &line, &line_x),
		"cursor geometry");
	require(shaped_run_hit(run, PANGO_PIXELS(strong.x),
		PANGO_PIXELS(strong.y + strong.height / 2), &hit), "hit geometry");
	if (!strcmp(item->id, "ascii"))
		require(hit.inside && hit.byte_offset == 1, "ASCII cursor/hit");
	if (!strcmp(item->id, "combining"))
	{
		struct shaped_position begin, end, cluster_hit;
		PangoRectangle begin_rect, end_rect, unused;
		int x, y, oracle_line, oracle_line_x;
		require(item->bytes >= 3 && !memcmp(item->text, "e\314\201", 3) &&
			shaped_run_position(run, 0, &begin) &&
			shaped_run_position(run, 3, &end) &&
			shaped_run_cursor(run, begin, &begin_rect, &unused,
				&oracle_line, &oracle_line_x) &&
			shaped_run_cursor(run, end, &end_rect, &unused,
				&oracle_line, &oracle_line_x) && end_rect.x > begin_rect.x,
			"known combining cluster geometry");
		x = PANGO_PIXELS(begin_rect.x +
			(end_rect.x - begin_rect.x) * 3 / 4);
		y = PANGO_PIXELS(begin_rect.y + begin_rect.height / 2);
		require(shaped_run_hit(run, x, y, &cluster_hit) &&
			cluster_hit.inside && cluster_hit.byte_index == 0 &&
			cluster_hit.trailing_chars == 2 && cluster_hit.byte_offset == 3,
			"combining trailing counts scalars, not bytes");
		printf(",\"combining_hit_oracle\":true,\"combining_hit\":");
		position_json(cluster_hit);
	}
	if (!strcmp(item->id, "bidi"))
	{
		struct shaped_position six, eight;
		PangoRectangle six_rect, eight_rect, unused;
		int oracle_line, oracle_line_x;
		require(shaped_run_position(run, 6, &six) &&
			shaped_run_position(run, 8, &eight) &&
			shaped_run_cursor(run, six, &six_rect, &unused,
				&oracle_line, &oracle_line_x) &&
			shaped_run_cursor(run, eight, &eight_rect, &unused,
				&oracle_line, &oracle_line_x) && eight_rect.x < six_rect.x,
			"internal Hebrew cursor order");
		printf(",\"bidi_rtl_cursor_oracle\":true,\"bidi_internal_x\":[%d,%d]",
			six_rect.x, eight_rect.x);
	}
	hit_done = seconds();
	printf(",\"hit\":"); position_json(hit);
	printf(",\"cursor_pango_units\":[%d,%d,%d,%d],\"affinity_line\":%d,"
		"\"affinity_line_x\":%d,\"visual_moves\":[", strong.x, strong.y,
		strong.width, strong.height, line, line_x);
	if (!strcmp(item->id, "bidi"))
		for (int i = 0; i < 32; i++)
		{
			struct shaped_position next;
			require(shaped_run_move(run, position, 1, &next), "bidi move");
			if (!next.edge && next.byte_offset < position.byte_offset)
				bidi_decrease = true;
			if (i) putchar(',');
			position_json(next);
			position = next;
			if (next.edge) break;
			require(i < 31, "bidi traversal exceeded bound");
		}
	printf("]");
	if (!strcmp(item->id, "bidi"))
	{
		require(bidi_decrease, "visual Right needs a logical byte decrease");
		printf(",\"bidi_visual_decrease_oracle\":true");
	}
	draw_start = seconds();
	draw(scene, run, 0, row);
	require(shaped_run_mode(run, SHAPED_WRAP, scene->width), "wrap mode");
	pango_layout_get_pixel_size(shaped_run_layout(run), NULL, &wrap_height);
	lines = pango_layout_get_line_count(shaped_run_layout(run));
	draw(scene, run, 1, row);
	require(shaped_run_mode(run, SHAPED_ELLIPSIS, scene->width), "ellipsis");
	pango_layout_get_pixel_size(shaped_run_layout(run), NULL, &ellipsis_height);
	draw(scene, run, 2, row);
	XSync(scene->display, False);
	draw_done = seconds();
	require(retained == shaped_run_layout(run), "views replaced retained layout");
	printf(",\"natural_width\":%d,\"natural_height\":%d,\"wrap_lines\":%d,"
		"\"wrap_height\":%d,\"ellipsis_height\":%d,\"ellipsized\":%s,"
		"\"clipped\":[%s,%s,%s],\"prepare_seconds\":%.9f,"
		"\"same_layout\":true,\"hit_seconds\":%.9f,"
		"\"draw_sync_seconds\":%.9f}\n", width,
		height, lines, wrap_height, ellipsis_height,
		pango_layout_is_ellipsized(shaped_run_layout(run)) ? "true" : "false",
		width > 304 || height > CONTENT_HEIGHT ? "true" : "false",
		wrap_height > CONTENT_HEIGHT ? "true" : "false",
		ellipsis_height > CONTENT_HEIGHT ? "true" : "false", prepared - start,
		hit_done - hit_start, draw_done - draw_start);
	if (!strcmp(item->id, "long-combining"))
		require(lines > 1 && pango_layout_is_ellipsized(
			shaped_run_layout(run)), "long wrap/ellipsis contract");
	shaped_run_free(run);
	shaped_owned_run = NULL;
}

static void edits(struct scene *scene)
{
	static const char *names[] = {"combining-backspace", "zwj-backspace",
		"flag-backspace", "literal-insert", "mixed-bidi-backspace",
		"visual-ascii-insert", "context-merge-insert",
		"context-merge-backspace"};
	static const char *before[] = {"e\314\201",
		"\360\237\221\251\342\200\215\360\237\222\273",
		"\360\237\207\272\360\237\207\270", "a\314\201b",
		"abc \327\220\327\221\327\222 123", "abc", "\314\201b",
		"\360\237\207\272x\360\237\207\270"};
	static const char *expected[] = {"", "", "",
		"a\314\201\360\237\221\251\342\200\215\360\237\222\273b",
		"abc \327\220\327\221\327\222 12", "abZc", "a\314\201b",
		"\360\237\207\272\360\237\207\270"};
	for (int i = 0; i < 8; i++)
	{
		struct shaped_run *run = shaped_run_new(scene->context, scene->font,
			scene->size, (const unsigned char *)before[i], strlen(before[i]));
		PangoLayout *retained;
		struct shaped_position position = {0}, next = {0};
		PangoRectangle strong, weak;
		int line, line_x;
		size_t byte = i == 3 ? 3 : i == 6 ? 0 : i == 7 ? 5 :
			strlen(before[i]);
		double start = seconds(), edited;
		shaped_owned_run = run;
		require(run && shaped_run_position(run, byte, &position), "edit start");
		retained = shaped_run_layout(run);
		require(shaped_run_cursor(run, position, &strong, &weak, &line,
			&line_x), "edit geometry");
		draw(scene, run, 0, 18 + i);
		if (i == 5)
		{
			for (int step = 0; step < 3; step++)
			{
				require(shaped_run_move(run, position,
					step == 1 ? 1 : -1, &next), "ASCII visual move");
				require(!next.edge && next.byte_offset ==
					(size_t)(step == 1 ? 3 : 2), "visual move oracle");
				position = next;
			}
			byte = position.byte_offset;
		}
		if (i == 3 || i == 5 || i == 6)
			require(shaped_run_insert(run, &byte, (const unsigned char *)
				(i == 3 ? before[1] : i == 5 ? "Z" : "a"),
				i == 3 ? strlen(before[1]) : 1),
				"literal insertion");
		else require(shaped_run_backspace(run, &byte), "logical backspace");
		edited = seconds();
		require(retained == shaped_run_layout(run) &&
			shaped_run_bytes(run) == strlen(expected[i]) &&
			!memcmp(shaped_run_text(run), expected[i], strlen(expected[i])),
			"independent literal edit oracle");
		if (i == 6 || i == 7)
			require(byte == (size_t)(i == 6 ? 3 : 8),
				"context merge forward cursor snap");
		require(shaped_run_position(run, byte, &position) &&
			shaped_run_cursor(run, position, &strong, &weak, &line, &line_x),
			"post-edit cursor");
		draw(scene, run, 1, 18 + i);
		XSync(scene->display, False);
		printf("{\"type\":\"edit\",\"name\":"); json_string(names[i]);
		printf(",\"before_hex\":"); hex((const unsigned char *)before[i],
			strlen(before[i]));
		printf(",\"after_hex\":"); hex(shaped_run_text(run), shaped_run_bytes(run));
		printf(",\"expected_hex\":"); hex((const unsigned char *)expected[i],
			strlen(expected[i]));
		printf(",\"position\":"); position_json(position);
		printf(",\"after_byte\":%zu,\"same_layout\":true,"
			"\"edit_seconds\":%.9f,"
			"\"draw_sync_seconds\":%.9f,\"passed\":true}\n",
			byte, edited - start, seconds() - edited);
		shaped_run_free(run);
		shaped_owned_run = NULL;
	}
}

static void invalid_inputs(struct scene *scene)
{
	static unsigned char oversized[SHAPED_RUN_LIMIT + 1];
	const unsigned char nul[] = {'a', 0, 'b'};
	struct shaped_run *run = shaped_run_new(scene->context, scene->font,
		scene->size, (const unsigned char *)"e\314\201", 3);
	struct shaped_position position;
	size_t byte = 3;
	shaped_owned_run = run;
	memset(oversized, 'a', sizeof(oversized));
	require(run && !shaped_run_valid(nul, sizeof(nul)) &&
		!shaped_run_valid((const unsigned char *)"\360\050\214\050", 4) &&
		!shaped_run_valid((const unsigned char *)"\001", 1) &&
		!shaped_run_valid(oversized, sizeof(oversized)) &&
		!shaped_run_position(run, 2, &position) &&
		!shaped_run_replace(run, nul, sizeof(nul)) &&
		!shaped_run_insert(run, &byte, oversized, sizeof(oversized)) &&
		byte == 3 && shaped_run_bytes(run) == 3 &&
		!memcmp(shaped_run_text(run), "e\314\201", 3), "negative protocol");
	shaped_run_free(run);
	shaped_owned_run = NULL;
	printf("{\"type\":\"protocol\",\"malformed_nul_control_oversize\":true,"
		"\"invalid_cursor\":true,\"failed_edit_preserves_bytes\":true,"
		"\"passed\":true}\n");
}

static unsigned char channel(unsigned long pixel, unsigned long mask)
{
	unsigned shift = 0;
	if (!mask) return 0;
	while (!(mask & 1)) { mask >>= 1; shift++; }
	return (unsigned char)(((pixel >> shift) & mask) * 255 / mask);
}

static unsigned long atlas(struct scene *scene, const char *path)
{
	Visual *visual = DefaultVisual(scene->display, scene->screen);
	XImage *image = XGetImage(scene->display, scene->atlas, 0, 0,
		ATLAS_WIDTH, ATLAS_HEIGHT, AllPlanes, ZPixmap);
	FILE *file = fopen(path, "wbx");
	unsigned long ink = 0;
	require(image && file, "atlas image/output unavailable");
	/* Pixmap XImages can omit visual masks. Decode with the same default
	 * visual/depth used for this pixmap, Xft draw and allocated colors. */
	require(visual->class == TrueColor && visual->red_mask &&
		visual->green_mask && visual->blue_mask &&
		image->depth == DefaultDepth(scene->display, scene->screen),
		"atlas requires matching TrueColor visual/depth");
	scene->export_depth = image->depth;
	scene->export_masks[0] = visual->red_mask;
	scene->export_masks[1] = visual->green_mask;
	scene->export_masks[2] = visual->blue_mask;
	fprintf(file, "P6\n%d %d\n255\n", ATLAS_WIDTH, ATLAS_HEIGHT);
	for (int y = 0; y < ATLAS_HEIGHT; y++)
		for (int x = 0; x < ATLAS_WIDTH; x++)
		{
			unsigned long pixel = XGetPixel(image, x, y);
			unsigned char rgb[] = {channel(pixel, scene->export_masks[0]),
				channel(pixel, scene->export_masks[1]),
				channel(pixel, scene->export_masks[2])};
			ink += pixel != scene->background.pixel;
			require(fwrite(rgb, 1, 3, file) == 3, "atlas write failure");
		}
	require(fclose(file) == 0, "atlas close failure");
	XDestroyImage(image);
	return ink;
}

int main(int argc, char **argv)
{
	static struct input_case cases[CASE_LIMIT];
	static struct scene scene = {.font = "DejaVu Sans", .theme = "dark",
		.size = 16, .width = 240};
	const char *workload = "tests/text_eval/workload.tsv", *output = NULL;
	PangoFontMap *map;
	unsigned long ink;
	for (int i = 1; i < argc; i++)
	{
		require(i + 1 < argc, "option needs a value");
		if (!strcmp(argv[i], "--workload")) workload = argv[++i];
		else if (!strcmp(argv[i], "--out")) output = argv[++i];
		else if (!strcmp(argv[i], "--font")) scene.font = argv[++i];
		else if (!strcmp(argv[i], "--size"))
			scene.size = number(argv[++i], 8, 48);
		else if (!strcmp(argv[i], "--width"))
			scene.width = number(argv[++i], 64, 280);
		else if (!strcmp(argv[i], "--theme")) scene.theme = argv[++i];
		else require(false, "unknown option");
	}
	require(output && *scene.font && strlen(scene.font) <= 256, "out/font");
	require(!strcmp(scene.theme, "dark") || !strcmp(scene.theme, "light") ||
		!strcmp(scene.theme, "classic"), "theme must be dark/light/classic");
	scene.bg = !strcmp(scene.theme, "dark") ? "#202a31" :
		!strcmp(scene.theme, "light") ? "#faf6ee" : "#d9d9d9";
	scene.fg = !strcmp(scene.theme, "dark") ? "#e5edf0" :
		!strcmp(scene.theme, "light") ? "#38302b" : "#202020";
	require(setlocale(LC_ALL, "") != NULL, "locale unavailable");
	load_cases(workload, cases);
	scene.display = XOpenDisplay(NULL);
	require(scene.display != NULL, "existing authorized X display required");
	shaped_owned_scene = &scene;
	require(atexit(cleanup) == 0, "cleanup registration");
	XSetErrorHandler(on_x_error);
	scene.screen = DefaultScreen(scene.display);
	map = pango_xft_get_font_map(scene.display, scene.screen); /* borrowed */
	require(strlen(G_OBJECT_TYPE_NAME(map)) < sizeof(scene.font_map_type),
		"font-map type bound");
	strcpy(scene.font_map_type, G_OBJECT_TYPE_NAME(map));
	scene.context = pango_font_map_create_context(map);
	scene.foreground_allocated = XftColorAllocName(scene.display,
		DefaultVisual(scene.display,
		scene.screen), DefaultColormap(scene.display, scene.screen),
		scene.fg, &scene.foreground);
	scene.background_allocated = XftColorAllocName(scene.display,
		DefaultVisual(scene.display, scene.screen), DefaultColormap(scene.display,
		scene.screen), scene.bg, &scene.background);
	require(scene.foreground_allocated && scene.background_allocated,
		"scene color allocation");
	scene.atlas = XCreatePixmap(scene.display, RootWindow(scene.display,
		scene.screen), ATLAS_WIDTH, ATLAS_HEIGHT,
		DefaultDepth(scene.display, scene.screen));
	scene.gc = XCreateGC(scene.display, scene.atlas, 0, NULL);
	XSetForeground(scene.display, scene.gc, scene.background.pixel);
	XFillRectangle(scene.display, scene.atlas, scene.gc, 0, 0,
		ATLAS_WIDTH, ATLAS_HEIGHT);
	scene.draw = XftDrawCreate(scene.display, scene.atlas,
		DefaultVisual(scene.display, scene.screen),
		DefaultColormap(scene.display, scene.screen));
	require(scene.draw != NULL, "Xft draw allocation");
	invalid_inputs(&scene);
	for (int i = 0; i < CASE_LIMIT; i++) case_json(&scene, &cases[i], i);
	edits(&scene);
	ink = atlas(&scene, output);
	cleanup();
	printf("{\"type\":\"summary\",\"cases\":18,\"edits\":8,\"x_errors\":%u,"
		"\"ink_pixels\":%lu,\"theme\":", shaped_x_errors, ink);
	json_string(scene.theme);
	printf(",\"size\":%d,\"width\":%d,\"font\":", scene.size, scene.width);
	json_string(scene.font);
	printf(",\"foreground\":"); json_string(scene.fg);
	printf(",\"background\":"); json_string(scene.bg);
	printf(",\"palette_source\":\"Slate/Dune tokens; synthetic classic scene\","
		"\"pango_version\":");
	json_string(pango_version_string());
	printf(",\"font_map_type\":"); json_string(scene.font_map_type);
	printf(",\"export_visual\":\"DefaultVisual TrueColor\",\"export_depth\":%d,"
		"\"export_masks\":[%lu,%lu,%lu]", scene.export_depth,
		scene.export_masks[0], scene.export_masks[1], scene.export_masks[2]);
	printf(",\"row_height\":76,\"atlas_width\":1024,"
		"\"atlas_height\":2048,\"atlas_bytes\":6291473,\"clean_teardown\":true,"
		"\"passed\":%s}\n", !shaped_x_errors && ink ? "true" : "false");
	return shaped_x_errors || !ink ? 1 : 0;
}
