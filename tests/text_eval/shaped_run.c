/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2 or later.
 * Evaluation only; no production text engine or font cache is changed. */
#include "config.h"
#include "shaped_run.h"
#include <limits.h>
#include <string.h>

struct shaped_run
{
	PangoLayout *layout;
	unsigned char text[SHAPED_RUN_LIMIT + 1];
	size_t bytes, scalars, offsets[SHAPED_RUN_LIMIT + 1];
};

bool shaped_run_valid(const unsigned char *text, size_t bytes)
{
	if (text == NULL || bytes > SHAPED_RUN_LIMIT ||
	    memchr(text, 0, bytes) || !g_utf8_validate((const char *)text, bytes,
	    NULL)) return false;
	for (size_t i = 0; i < bytes;)
	{
		gunichar scalar = g_utf8_get_char((const char *)text + i);
		if (scalar == '\r' && i + 1 < bytes && text[i + 1] == '\n')
		{
			i += 2; /* Frozen CRLF case is a literal paragraph boundary. */
			continue;
		}
		if (g_unichar_iscntrl(scalar)) return false;
		i = g_utf8_next_char((const char *)text + i) - (const char *)text;
	}
	return true;
}

bool shaped_run_replace(struct shaped_run *run, const unsigned char *text,
	size_t bytes)
{
	if (run == NULL || !shaped_run_valid(text, bytes)) return false;
	memmove(run->text, text, bytes);
	run->text[bytes] = 0;
	run->bytes = bytes;
	run->scalars = 0;
	for (size_t i = 0; i < bytes;)
	{
		run->offsets[run->scalars++] = i;
		i = g_utf8_next_char((char *)run->text + i) - (char *)run->text;
	}
	run->offsets[run->scalars] = bytes;
	pango_layout_set_text(run->layout, (char *)run->text, (int)bytes);
	return true;
}

struct shaped_run *shaped_run_new(PangoContext *context, const char *font,
	int pixel_size, const unsigned char *text, size_t bytes)
{
	struct shaped_run *run;
	PangoFontDescription *description;
	if (context == NULL || font == NULL || !*font || strlen(font) > 256 ||
	    pixel_size < 8 || pixel_size > 48 || !shaped_run_valid(text, bytes))
		return NULL;
	run = g_new0(struct shaped_run, 1);
	run->layout = pango_layout_new(context);
	description = pango_font_description_new();
	pango_font_description_set_family(description, font);
	pango_font_description_set_absolute_size(description,
		pixel_size * PANGO_SCALE);
	pango_layout_set_font_description(run->layout, description);
	pango_font_description_free(description);
	shaped_run_replace(run, text, bytes);
	return run;
}

void shaped_run_free(struct shaped_run *run)
{
	if (run == NULL) return;
	g_object_unref(run->layout);
	g_free(run);
}

const unsigned char *shaped_run_text(const struct shaped_run *run)
{ return run->text; }
size_t shaped_run_bytes(const struct shaped_run *run) { return run->bytes; }
size_t shaped_run_scalars(const struct shaped_run *run) { return run->scalars; }
PangoLayout *shaped_run_layout(struct shaped_run *run) { return run->layout; }

static int scalar_index(const struct shaped_run *run, size_t byte)
{
	for (size_t i = 0; i <= run->scalars; i++)
		if (run->offsets[i] == byte) return (int)i;
	return -1;
}

bool shaped_run_boundary(struct shaped_run *run, size_t byte)
{
	int count = 0, index = scalar_index(run, byte);
	const PangoLogAttr *attrs = pango_layout_get_log_attrs_readonly(
		run->layout, &count);
	return index >= 0 && index < count && attrs[index].is_cursor_position;
}

/* API contract: xy_to_index/move_cursor_visually trailing counts characters.
 * https://docs.gtk.org/Pango/method.Layout.xy_to_index.html
 * https://docs.gtk.org/Pango/method.Layout.move_cursor_visually.html */
static bool resolve(struct shaped_run *run, int index, int trailing,
	struct shaped_position *position)
{
	int scalar;
	*position = (struct shaped_position){.byte_index = index,
		.trailing_chars = trailing};
	if (index == -1 || index == G_MAXINT)
	{
		position->edge = index == -1 ? -1 : 1;
		return true;
	}
	if (index < 0 || (size_t)index > run->bytes || trailing < 0)
		return false;
	scalar = scalar_index(run, (size_t)index);
	if (scalar < 0 || (size_t)trailing > run->scalars - (size_t)scalar)
		return false;
	position->byte_offset = run->offsets[scalar + trailing];
	return shaped_run_boundary(run, position->byte_offset);
}

bool shaped_run_position(struct shaped_run *run, size_t byte,
	struct shaped_position *position)
{
	*position = (struct shaped_position){0};
	return byte <= run->bytes && resolve(run, (int)byte, 0, position);
}

bool shaped_run_hit(struct shaped_run *run, int x_pixel, int y_pixel,
	struct shaped_position *position)
{
	int index = 0, trailing = 0;
	bool inside;
	*position = (struct shaped_position){0};
	if (x_pixel < -32768 || x_pixel > 32768 ||
	    y_pixel < -32768 || y_pixel > 32768) return false;
	inside = pango_layout_xy_to_index(run->layout, x_pixel * PANGO_SCALE,
		y_pixel * PANGO_SCALE, &index, &trailing);
	if (!resolve(run, index, trailing, position)) return false;
	position->inside = inside;
	return true;
}

bool shaped_run_move(struct shaped_run *run, struct shaped_position old,
	int direction, struct shaped_position *position)
{
	int index = 0, trailing = 0;
	struct shaped_position validated;
	*position = (struct shaped_position){0};
	if ((direction != -1 && direction != 1) || old.edge ||
	    !resolve(run, old.byte_index, old.trailing_chars, &validated) ||
	    validated.byte_offset != old.byte_offset) return false;
	pango_layout_move_cursor_visually(run->layout, TRUE, old.byte_index,
		old.trailing_chars, direction, &index, &trailing);
	return resolve(run, index, trailing, position);
}

bool shaped_run_cursor(struct shaped_run *run, struct shaped_position position,
	PangoRectangle *strong, PangoRectangle *weak, int *line, int *line_x)
{
	struct shaped_position validated;
	*strong = *weak = (PangoRectangle){0};
	*line = *line_x = 0;
	if (position.edge || !resolve(run, position.byte_index,
	    position.trailing_chars, &validated) ||
	    validated.byte_offset != position.byte_offset) return false;
	pango_layout_get_cursor_pos(run->layout, (int)position.byte_offset,
		strong, weak);
	pango_layout_index_to_line_x(run->layout, position.byte_index,
		position.trailing_chars != 0, line, line_x);
	return true;
}

bool shaped_run_backspace(struct shaped_run *run, size_t *byte)
{
	size_t previous, bytes;
	unsigned char joined[SHAPED_RUN_LIMIT + 1];
	int count, scalar;
	const PangoLogAttr *attrs;
	if (*byte == 0 || !shaped_run_boundary(run, *byte)) return false;
	scalar = scalar_index(run, *byte);
	attrs = pango_layout_get_log_attrs_readonly(run->layout, &count);
	while (--scalar > 0 && !attrs[scalar].is_cursor_position) {}
	previous = run->offsets[scalar];
	bytes = run->bytes - (*byte - previous);
	memcpy(joined, run->text, previous);
	memcpy(joined + previous, run->text + *byte, run->bytes - *byte);
	if (!shaped_run_replace(run, joined, bytes)) return false;
	/* Context can join newly adjacent scalars. Match Form's forward snap
	 * without normalizing or dropping any identity bytes. */
	while (previous < run->bytes && !shaped_run_boundary(run, previous))
		previous++;
	*byte = previous;
	return true;
}

bool shaped_run_insert(struct shaped_run *run, size_t *byte,
	const unsigned char *text, size_t bytes)
{
	unsigned char joined[SHAPED_RUN_LIMIT + 1];
	if (!shaped_run_boundary(run, *byte) || bytes > SHAPED_RUN_LIMIT -
	    run->bytes || !shaped_run_valid(text, bytes)) return false;
	memcpy(joined, run->text, *byte);
	memcpy(joined + *byte, text, bytes);
	memcpy(joined + *byte + bytes, run->text + *byte, run->bytes - *byte);
	if (!shaped_run_replace(run, joined, run->bytes + bytes)) return false;
	*byte += bytes;
	while (*byte < run->bytes && !shaped_run_boundary(run, *byte)) (*byte)++;
	return true;
}

bool shaped_run_mode(struct shaped_run *run, enum shaped_mode mode, int width)
{
	if (width < 1 || width > 4096 || mode < SHAPED_NATURAL ||
	    mode > SHAPED_ELLIPSIS) return false;
	pango_layout_set_width(run->layout,
		mode == SHAPED_NATURAL ? -1 : width * PANGO_SCALE);
	pango_layout_set_wrap(run->layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_height(run->layout, -1);
	pango_layout_set_ellipsize(run->layout, mode == SHAPED_ELLIPSIS ?
		PANGO_ELLIPSIZE_END : PANGO_ELLIPSIZE_NONE);
	return true;
}

void shaped_run_draw(struct shaped_run *run, XftDraw *draw, XftColor *color,
	int x_pixel, int y_pixel)
{
	pango_xft_render_layout(draw, color, run->layout, x_pixel * PANGO_SCALE,
		y_pixel * PANGO_SCALE);
}
