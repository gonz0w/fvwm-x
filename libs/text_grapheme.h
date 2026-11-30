#ifndef FVWM_TEXT_GRAPHEME_H
#define FVWM_TEXT_GRAPHEME_H

#include <stdbool.h>
#include <stddef.h>

typedef struct
{
	size_t byte;
	size_t scalar;
} text_grapheme_point;

typedef struct
{
	text_grapheme_point previous, floor, ceiling, next, end;
} text_grapheme_positions;

typedef enum
{
	TEXT_GRAPHEME_OK,
	TEXT_GRAPHEME_UNAVAILABLE,
	TEXT_GRAPHEME_INVALID
} text_grapheme_result;

bool text_grapheme_available(void);
/* Locate a Unicode scalar offset without changing bytes or allocating memory.
 * floor/ceiling enclose the offset; they coincide at a cluster boundary.
 * previous/next are strictly adjacent boundaries (clamped at either end).
 * All positions are initialized on failure. Reject malformed UTF-8, lengths
 * above PTRDIFF_MAX and offsets beyond the text. No normalization is applied.
 * Callers keep AT-SPI character offsets separate from these grapheme points. */
text_grapheme_result text_grapheme_locate(const char *text, size_t bytes,
	size_t scalar, text_grapheme_positions *positions);

#endif
