/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"
#include "text_eval.h"
#include <fontconfig/fontconfig.h>
#include <stdio.h>
#include <string.h>
#if defined(TEXT_XFT) || defined(TEXT_PANGO_XFT)
#include <X11/Xft/Xft.h>
static Display *text_display;
#endif
#if defined(TEXT_XFT)
#include <fribidi.h>
static XftFont *text_font;
static const struct text_options *text_options;
#elif defined(TEXT_HARFBUZZ)
#include <hb-ft.h>
static FT_Library text_freetype;
static FT_Face text_face;
static hb_font_t *text_font;
static char text_font_file[1024];
#else
#include <pango/pangofc-font.h>
#if defined(TEXT_PANGO_XFT)
#include <pango/pangoxft.h>
#else
#include <pango/pangocairo.h>
#endif
static PangoFontMap *text_font_map;
static PangoContext *text_context;
static PangoFontDescription *text_description;
static int text_wrap_width;
#endif

#if !defined(TEXT_HARFBUZZ)
static void record_font(struct text_result *result, FcPattern *pattern)
{
	FcChar8 *path = NULL;
	if (FcPatternGetString(pattern, FC_FILE, 0, &path) != FcResultMatch)
		return;
	/* This finite list is diagnostic only; truncation is made visible. */
	if (strstr(result->fonts, (const char *)path)) return;
	size_t have = strlen(result->fonts), need = strlen((const char *)path);
	if (have + need + 2 >= sizeof(result->fonts))
	{
		if (!strstr(result->fonts, "[truncated]"))
			snprintf(result->fonts + have, sizeof(result->fonts) - have,
			    ";[truncated]");
		return;
	}
	snprintf(result->fonts + have, sizeof(result->fonts) - have,
	    "%s%s", have ? ";" : "", path);
}
#endif

int text_backend_open(const struct text_options *options)
{
#if defined(TEXT_XFT) || defined(TEXT_PANGO_XFT)
	text_display = XOpenDisplay(NULL);
	if (!text_display) return 0;
#endif
#if defined(TEXT_XFT)
	text_options = options;
	text_font = XftFontOpen(text_display, DefaultScreen(text_display),
	    XFT_FAMILY, XftTypeString, options->font,
	    XFT_PIXEL_SIZE, XftTypeDouble, options->size, NULL);
	return text_font != NULL;
#elif defined(TEXT_HARFBUZZ)
	FcPattern *pattern, *match;
	FcChar8 *path;
	FcResult status;
	int index = 0;
	pattern = FcPatternCreate();
	if (!pattern) return 0;
	FcPatternAddString(pattern, FC_FAMILY, (const FcChar8 *)options->font);
	FcPatternAddDouble(pattern, FC_PIXEL_SIZE, options->size);
	FcConfigSubstitute(NULL, pattern, FcMatchPattern);
	FcDefaultSubstitute(pattern);
	match = FcFontMatch(NULL, pattern, &status);
	FcPatternDestroy(pattern);
	if (!match) return 0;
	if (FcPatternGetString(match, FC_FILE, 0, &path) != FcResultMatch)
	{
		FcPatternDestroy(match);
		return 0;
	}
	FcPatternGetInteger(match, FC_INDEX, 0, &index);
	snprintf(text_font_file, sizeof(text_font_file), "%s", path);
	int failed = FT_Init_FreeType(&text_freetype) ||
	    FT_New_Face(text_freetype, (const char *)path, index, &text_face);
	FcPatternDestroy(match);
	if (failed || FT_Set_Pixel_Sizes(text_face, 0, (unsigned)options->size))
		return 0;
	text_font = hb_ft_font_create_referenced(text_face);
	return text_font != NULL;
#else
#if defined(TEXT_PANGO_XFT)
	text_font_map = pango_xft_get_font_map(text_display,
	    DefaultScreen(text_display));
#else
	text_font_map = pango_cairo_font_map_new();
#endif
	if (!text_font_map) return 0;
	text_context = pango_font_map_create_context(text_font_map);
	text_description = pango_font_description_new();
	if (!text_context || !text_description) return 0;
	pango_font_description_set_family(text_description, options->font);
	pango_font_description_set_absolute_size(text_description,
	    options->size * PANGO_SCALE);
	text_wrap_width = options->width * PANGO_SCALE;
	return 1;
#endif
}

const char *text_backend_version(void)
{
#if defined(TEXT_XFT)
	return "Xft " TEXT_LIBRARY_VERSION " + FriBidi " FRIBIDI_VERSION
	    " scalar model (not Flocale/FBidi equivalent)";
#elif defined(TEXT_HARFBUZZ)
	return hb_version_string();
#else
	return pango_version_string();
#endif
}

int text_backend_run(const struct text_case *input, struct text_result *result)
{
	if (!input->valid) return 1;
#if defined(TEXT_XFT)
	FriBidiChar visual[TEXT_LIMIT];
	FriBidiParType direction = FRIBIDI_PAR_ON;
	if (!fribidi_log2vis(input->codepoints, (FriBidiStrIndex)input->scalars,
	    &direction, visual, NULL, NULL, NULL)) return 0;
	result->width = 0;
	result->glyphs = (int)input->scalars;
	result->missing = 0;
	result->fallbacks = 0;
	for (size_t i = 0; i < input->scalars; i++)
	{
		XftFont *font = text_font;
		XGlyphInfo extents;
		if (!XftCharExists(text_display, font, visual[i]))
		{
			FcCharSet *charset = FcCharSetCreate();
			FcPattern *pattern = FcPatternCreate(), *match;
			FcResult status;
			if (!charset || !pattern)
			{
				if (charset) FcCharSetDestroy(charset);
				if (pattern) FcPatternDestroy(pattern);
				return 0;
			}
			FcCharSetAddChar(charset, visual[i]);
			FcPatternAddCharSet(pattern, FC_CHARSET, charset);
			FcPatternAddDouble(pattern, FC_PIXEL_SIZE, text_options->size);
			match = XftFontMatch(text_display,
			    DefaultScreen(text_display), pattern, &status);
			FcCharSetDestroy(charset);
			FcPatternDestroy(pattern);
			if (match)
			{
				font = XftFontOpenPattern(text_display, match);
				if (!font) FcPatternDestroy(match);
			}
			if (!font) font = text_font;
			if (font != text_font) result->fallbacks++;
		}
		if (!XftCharExists(text_display, font, visual[i])) result->missing++;
		record_font(result, font->pattern);
		XftTextExtents32(text_display, font, &visual[i], 1, &extents);
		result->width += extents.xOff;
		if (font != text_font) XftFontClose(text_display, font);
	}
#elif defined(TEXT_HARFBUZZ)
	hb_buffer_t *buffer = hb_buffer_create();
	unsigned length;
	hb_glyph_info_t *glyphs;
	hb_glyph_position_t *positions;
	hb_buffer_add_utf8(buffer, (const char *)input->text,
	    (int)input->bytes, 0, (int)input->bytes);
	/* A single guessed run exposes the caller work HarfBuzz does not do:
	 * mixed-direction/script itemization and fallback are absent here. */
	hb_buffer_guess_segment_properties(buffer);
	hb_shape(text_font, buffer, NULL, 0);
	if (!hb_buffer_allocation_successful(buffer))
	{
		hb_buffer_destroy(buffer);
		return 0;
	}
	glyphs = hb_buffer_get_glyph_infos(buffer, &length);
	positions = hb_buffer_get_glyph_positions(buffer, NULL);
	result->glyphs = (int)length;
	result->missing = 0;
	result->fallbacks = 0;
	result->width = 0;
	for (unsigned i = 0; i < length; i++)
	{
		result->missing += glyphs[i].codepoint == 0;
		result->width += positions[i].x_advance / 64.0;
	}
	snprintf(result->fonts, sizeof(result->fonts), "%s", text_font_file);
	hb_buffer_destroy(buffer);
#else
	PangoLayout *layout = pango_layout_new(text_context);
	int width, height, attributes, byte, trailing;
	const PangoLogAttr *attrs;
	PangoLayoutIter *iter;
	if (!layout) return 0;
	pango_layout_set_font_description(layout, text_description);
	pango_layout_set_text(layout, (const char *)input->text, (int)input->bytes);
	pango_layout_get_size(layout, &width, &height);
	result->width = width / (double)PANGO_SCALE;
	result->missing = pango_layout_get_unknown_glyphs_count(layout);
	result->glyphs = 0;
	iter = pango_layout_get_iter(layout);
	do
	{
		PangoLayoutRun *run = pango_layout_iter_get_run_readonly(iter);
		if (!run) continue;
		result->glyphs += run->glyphs->num_glyphs;
		if (PANGO_IS_FC_FONT(run->item->analysis.font))
			record_font(result, pango_fc_font_get_pattern(
			    PANGO_FC_FONT(run->item->analysis.font)));
	} while (pango_layout_iter_next_run(iter));
	pango_layout_iter_free(iter);
	attrs = pango_layout_get_log_attrs_readonly(layout, &attributes);
	result->carets = 0;
	result->boundary_ok = 1;
	for (int i = 0; i < attributes; i++)
		if (attrs[i].is_cursor_position)
		{
			if ((size_t)i > input->scalars)
			{
				g_object_unref(layout);
				return 0;
			}
			result->boundary_ok &= text_boundary_matches(input,
			    result->carets, input->offsets[i]);
			result->carets++;
			if ((size_t)i < input->scalars)
				result->edit_backspace_byte = (int)input->offsets[i];
		}
	result->graphemes = result->carets - 1;
	result->boundary_ok &= result->graphemes == input->expected_graphemes;
	if (pango_layout_xy_to_index(layout, width / 2, height / 2,
	    &byte, &trailing))
	{
		result->hit_byte = byte;
		result->hit_trailing = trailing;
	}
	pango_layout_set_width(layout, text_wrap_width);
	pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
	result->wrap_lines = pango_layout_get_line_count(layout);
	pango_layout_set_height(layout, -1);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	result->ellipsized = pango_layout_is_ellipsized(layout);
	g_object_unref(layout);
#endif
	return 1;
}

void text_backend_close(void)
{
#if defined(TEXT_XFT)
	if (text_font) XftFontClose(text_display, text_font);
#elif defined(TEXT_HARFBUZZ)
	if (text_font) hb_font_destroy(text_font);
	if (text_face) FT_Done_Face(text_face);
	if (text_freetype) FT_Done_FreeType(text_freetype);
#else
	if (text_description) pango_font_description_free(text_description);
	if (text_context) g_object_unref(text_context);
#if defined(TEXT_PANGO_CAIRO)
	if (text_font_map) g_object_unref(text_font_map);
#else
	if (text_display) pango_xft_shutdown_display(text_display,
	    DefaultScreen(text_display));
#endif
#endif
#if defined(TEXT_XFT) || defined(TEXT_PANGO_XFT)
	if (text_display) XCloseDisplay(text_display);
#endif
}
