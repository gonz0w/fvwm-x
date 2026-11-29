/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"
#include "text_eval.h"
#include "libs/font_text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(TEXT_UTF8PROC)
#include <utf8proc.h>
#elif defined(TEXT_GRAPHEME)
#include <grapheme.h>
#endif

int text_backend_open(const struct text_options *options)
{
	(void)options;
	return 1;
}

const char *text_backend_version(void)
{
#if defined(TEXT_UTF8PROC)
	static char version[128];
	snprintf(version, sizeof(version), "utf8proc %s Unicode %s",
	    utf8proc_version(), utf8proc_unicode_version());
	return version;
#elif defined(TEXT_GRAPHEME)
	return "libgrapheme " TEXT_LIBRARY_VERSION;
#else
	return "libs/font_text.h scalar model; no Unicode boundary database";
#endif
}

int text_backend_run(const struct text_case *input, struct text_result *result)
{
#if defined(TEXT_UTF8PROC)
	utf8proc_int32_t previous = 0, state = 0;
	size_t offset = 0, previous_boundary = 0;
	int count = 0;
	int boundaries_ok = 1;
	utf8proc_uint8_t *mapped = NULL;
	utf8proc_ssize_t length;
	/* Invalid bytes are deliberately not passed through a replacement policy
	 * chosen by this harness. Record rejection and keep original input bytes. */
	if (!input->valid) return 1;
	while (offset < input->bytes)
	{
		utf8proc_int32_t scalar;
		utf8proc_ssize_t used = utf8proc_iterate(input->text + offset,
		    (utf8proc_ssize_t)(input->bytes - offset), &scalar);
		if (used <= 0) return 0;
		if (!count || utf8proc_grapheme_break_stateful(previous,
		    scalar, &state))
		{
			previous_boundary = offset;
			boundaries_ok &= text_boundary_matches(input, count, offset);
			count++;
		}
		previous = scalar;
		offset += (size_t)used;
	}
	result->graphemes = count;
	result->carets = count + 1;
	result->edit_backspace_byte = (int)previous_boundary;
	result->boundary_ok = boundaries_ok &&
	    count == input->expected_graphemes;
	length = utf8proc_map(input->text, (utf8proc_ssize_t)input->bytes,
	    &mapped, UTF8PROC_STABLE | UTF8PROC_COMPOSE);
	if (length < 0) return 0;
	result->normalized_bytes = (int)length;
	if (!strcmp(input->id, "combining"))
		result->normalization_ok = length == 5 &&
		    !memcmp(mapped, "\xc3\xa9 \xc3\x85", 5);
	free(mapped);
	length = utf8proc_map(input->text, (utf8proc_ssize_t)input->bytes,
	    &mapped, UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD);
	if (length < 0) return 0;
	result->folded_bytes = (int)length;
	if (!strcmp(input->id, "combining"))
		result->normalization_ok &= length == 5 &&
		    !memcmp(mapped, "\xc3\xa9 \xc3\xa5", 5);
	else if (!strcmp(input->id, "casefold"))
		result->normalization_ok = length == 7 &&
		    !memcmp(mapped, "strasse", 7);
	free(mapped);
#elif defined(TEXT_GRAPHEME)
	size_t offset = 0, previous_boundary = 0;
	int count = 0;
	int boundaries_ok = 1;
	if (!input->valid) return 1;
	while (offset < input->bytes)
	{
		size_t used = grapheme_next_character_break_utf8(
		    (const char *)input->text + offset, input->bytes - offset);
		if (!used || used > input->bytes - offset) return 0;
		previous_boundary = offset;
		boundaries_ok &= text_boundary_matches(input, count, offset);
		offset += used;
		count++;
	}
	result->graphemes = count;
	result->carets = count + 1;
	result->edit_backspace_byte = (int)previous_boundary;
	result->boundary_ok = boundaries_ok &&
	    count == input->expected_graphemes;
	result->word_segments = 0;
	for (offset = 0; offset < input->bytes;)
	{
		size_t used = grapheme_next_word_break_utf8(
		    (const char *)input->text + offset, input->bytes - offset);
		if (!used || used > input->bytes - offset) return 0;
		offset += used;
		result->word_segments++;
	}
	result->line_segments = 0;
	for (offset = 0; offset < input->bytes;)
	{
		size_t used = grapheme_next_line_break_utf8(
		    (const char *)input->text + offset, input->bytes - offset);
		if (!used || used > input->bytes - offset) return 0;
		offset += used;
		result->line_segments++;
	}
#else
	size_t offset = 0, previous_boundary = 0;
	int count = 0;
	while (offset < input->bytes)
	{
		uint32_t scalar;
		previous_boundary = offset;
		offset += font_text_utf8(input->text + offset,
		    input->bytes - offset, &scalar);
		count++;
	}
	result->carets = count + 1;
	result->edit_backspace_byte = (int)previous_boundary;
	/* Scalar positions are observed, not claimed grapheme support. */
	result->boundary_ok = count == input->expected_scalars;
#endif
	return 1;
}

void text_backend_close(void)
{
}
