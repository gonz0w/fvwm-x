/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"
#include "libs/text_grapheme.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>

#if HAVE_TEXT_GRAPHEMES
static void check(const char *text, const size_t *bytes, const size_t *scalars,
	size_t boundaries)
{
	const size_t total = scalars[boundaries - 1];

	for (size_t cursor = 0; cursor <= total; cursor++)
	{
		text_grapheme_positions positions;
		size_t floor = 0, ceiling, previous, next;

		while (floor + 1 < boundaries && scalars[floor + 1] <= cursor)
			floor++;
		ceiling = scalars[floor] == cursor ? floor : floor + 1;
		previous = scalars[floor] == cursor && floor != 0 ? floor - 1 :
			floor;
		next = floor + 1 < boundaries ? floor + 1 : floor;
		assert(text_grapheme_locate(text, strlen(text), cursor,
			&positions) == TEXT_GRAPHEME_OK);
		assert(positions.floor.byte == bytes[floor]);
		assert(positions.floor.scalar == scalars[floor]);
		assert(positions.ceiling.byte == bytes[ceiling]);
		assert(positions.ceiling.scalar == scalars[ceiling]);
		assert(positions.previous.byte == bytes[previous]);
		assert(positions.previous.scalar == scalars[previous]);
		assert(positions.next.byte == bytes[next]);
		assert(positions.next.scalar == scalars[next]);
		assert(positions.end.byte == strlen(text));
		assert(positions.end.scalar == total);
	}
}

static void invalid(const char *text, size_t bytes, size_t scalar)
{
	text_grapheme_positions positions, empty = {0};

	memset(&positions, 0xff, sizeof(positions));
	assert(text_grapheme_locate(text, bytes, scalar, &positions) ==
		TEXT_GRAPHEME_INVALID);
	assert(memcmp(&positions, &empty, sizeof(positions)) == 0);
}
#endif

int main(void)
{
#if HAVE_TEXT_GRAPHEMES
	assert(text_grapheme_available());
	{
		const size_t bytes[] = {0, 3, 4};
		const size_t scalars[] = {0, 2, 3};

		check("a\xcc\x81z", bytes, scalars, 3);
	}
	{
		const size_t bytes[] = {0, 11, 12};
		const size_t scalars[] = {0, 3, 4};

		check("\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbbz",
			bytes, scalars, 3);
	}
	{
		const size_t bytes[] = {0, 25};
		const size_t scalars[] = {0, 7};

		check("\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9"
			"\xe2\x80\x8d\xf0\x9f\x91\xa7"
			"\xe2\x80\x8d\xf0\x9f\x91\xa6",
			bytes, scalars, 2);
	}
	{
		const size_t bytes[] = {0, 8, 16, 20};
		const size_t scalars[] = {0, 2, 4, 5};

		/* Regional-indicator parity: two pairs, then one singleton. */
		check("\xf0\x9f\x87\xa6\xf0\x9f\x87\xa7"
			"\xf0\x9f\x87\xa8\xf0\x9f\x87\xa9\xf0\x9f\x87\xaa",
			bytes, scalars, 4);
	}
	{
		const size_t bytes[] = {0, 8};
		const size_t scalars[] = {0, 2};

		/* Result after removing the separator between two indicators. */
		check("\xf0\x9f\x87\xa6\xf0\x9f\x87\xa7",
			bytes, scalars, 2);
	}
	{
		const size_t bytes[] = {0, 8, 9};
		const size_t scalars[] = {0, 2, 3};

		check("\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbdz", bytes, scalars, 3);
	}
	{
		const size_t bytes[] = {0, 6};
		const size_t scalars[] = {0, 2};

		check("\xe0\xa4\x95\xe0\xa4\xbf", bytes, scalars, 2);
	}
	{
		const size_t bytes[] = {0, 9};
		const size_t scalars[] = {0, 3};

		check("\xe1\x84\x80\xe1\x85\xa1\xe1\x86\xa8",
			bytes, scalars, 2);
	}
	{
		const size_t bytes[] = {0, 1, 3, 4};
		const size_t scalars[] = {0, 1, 3, 4};

		check("a\r\nz", bytes, scalars, 4);
	}
	{
		const size_t bytes[] = {0, 3};
		const size_t scalars[] = {0, 1};

		check("\xef\xbf\xbd", bytes, scalars, 2);
	}
	{
		const size_t empty[] = {0};
		text_grapheme_positions positions;

		check("", empty, empty, 1);
		assert(text_grapheme_locate(NULL, 0, 0, &positions) ==
			TEXT_GRAPHEME_OK);
	}
	{
		char text[4098];
		text_grapheme_positions positions;

		text[0] = 'a';
		for (size_t i = 1; i < 4097; i += 2)
		{
			text[i] = '\xcc';
			text[i + 1] = '\x81';
		}
		text[4097] = 'z';
		assert(text_grapheme_locate(text, sizeof(text), 1024,
			&positions) == TEXT_GRAPHEME_OK);
		assert(positions.floor.byte == 0 &&
			positions.floor.scalar == 0);
		assert(positions.ceiling.byte == 4097 &&
			positions.ceiling.scalar == 2049);
		assert(positions.end.byte == 4098 &&
			positions.end.scalar == 2050);
	}
	invalid(NULL, 1, 0);
	invalid("a", 1, 2);
	invalid("", 0, 1);
	invalid("\x80", 1, 0);
	invalid("\xc0\x80", 2, 0);
	invalid("\xed\xa0\x80", 3, 0);
	invalid("\xf4\x90\x80\x80", 4, 0);
	invalid("\xe2\x82", 2, 0);
	invalid("a", (size_t)PTRDIFF_MAX + 1, 0);
	assert(text_grapheme_locate("a", 1, 0, NULL) == TEXT_GRAPHEME_INVALID);
#else
	text_grapheme_positions positions, empty = {0};

	assert(!text_grapheme_available());
	memset(&positions, 0xff, sizeof(positions));
	assert(text_grapheme_locate("a", 1, 0, &positions) ==
		TEXT_GRAPHEME_UNAVAILABLE);
	assert(memcmp(&positions, &empty, sizeof(positions)) == 0);
#endif
	return 0;
}
