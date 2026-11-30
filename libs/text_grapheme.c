/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"
#include "text_grapheme.h"
#include "font_text.h"
#include <stdint.h>
#include <string.h>
#if HAVE_TEXT_GRAPHEMES
#include <grapheme.h>
#endif

bool text_grapheme_available(void)
{
	return HAVE_TEXT_GRAPHEMES != 0;
}

text_grapheme_result text_grapheme_locate(const char *text, size_t bytes,
	size_t scalar, text_grapheme_positions *positions)
{
	if (positions == NULL)
		return TEXT_GRAPHEME_INVALID;
	memset(positions, 0, sizeof(*positions));
#if HAVE_TEXT_GRAPHEMES
	text_grapheme_point point = {0, 0}, preceding = {0, 0};
	text_grapheme_positions result = {0};
	size_t offset = 0, count = 0;
	bool located = false;

	if ((text == NULL && bytes != 0) || bytes > PTRDIFF_MAX)
		return TEXT_GRAPHEME_INVALID;
	/* Validate once before giving bounded data to the segmentation library.
	 * Literal U+FFFD is valid; a malformed replacement is distinct. */
	while (offset < bytes)
	{
		uint32_t value;
		size_t used = font_text_utf8(
			(const unsigned char *)text + offset,
			bytes - offset, &value);

		if (used == 0 || (used == 1 && value == 0xfffd))
			return TEXT_GRAPHEME_INVALID;
		offset += used;
		count++;
	}
	if (scalar > count)
		return TEXT_GRAPHEME_INVALID;
	while (point.byte < bytes)
	{
		text_grapheme_point following = point;
		size_t used = grapheme_next_character_break_utf8(
			text + point.byte, bytes - point.byte);

		if (used == 0 || used > bytes - point.byte)
			return TEXT_GRAPHEME_INVALID;
		following.byte += used;
		for (offset = point.byte; offset < following.byte;)
		{
			uint32_t value;

			offset += font_text_utf8(
				(const unsigned char *)text + offset,
				following.byte - offset, &value);
			following.scalar++;
		}
		if (!located && scalar < following.scalar)
		{
			result.floor = point;
			result.ceiling = scalar == point.scalar ? point :
				following;
			result.previous = scalar == point.scalar ? preceding :
				point;
			result.next = following;
			located = true;
		}
		preceding = point;
		point = following;
	}
	result.end = point;
	if (!located)
	{
		result.floor = result.ceiling = result.next = point;
		result.previous = preceding;
	}
	*positions = result;
	return TEXT_GRAPHEME_OK;
#else
	(void)text;
	(void)bytes;
	(void)scalar;
	return TEXT_GRAPHEME_UNAVAILABLE;
#endif
}
