#ifndef FVWM_TEXT_EVAL_H
#define FVWM_TEXT_EVAL_H

#include <stddef.h>
#include <stdint.h>

#define TEXT_LIMIT 8192
#define CASE_LIMIT 32

struct text_case
{
	char id[48];
	unsigned char text[TEXT_LIMIT + 1];
	size_t bytes, scalars;
	int expected_scalars, expected_graphemes, valid;
	size_t expected_offsets[TEXT_LIMIT + 1];
	uint32_t codepoints[TEXT_LIMIT];
	size_t offsets[TEXT_LIMIT + 1];
};

/* -1 means the backend does not supply that operation. */
struct text_result
{
	int graphemes, carets, glyphs, missing, fallbacks;
	int wrap_lines, ellipsized, hit_byte, hit_trailing;
	int normalized_bytes, folded_bytes, word_segments, line_segments;
	int normalization_ok;
	int edit_backspace_byte, boundary_ok;
	double width;
	char fonts[2048];
};

struct text_options
{
	const char *backend, *font;
	double size;
	int width;
};

int text_backend_open(const struct text_options *options);
int text_backend_run(const struct text_case *input, struct text_result *result);
void text_backend_close(void);
const char *text_backend_version(void);
void text_result_init(struct text_result *result);
int text_boundary_matches(const struct text_case *input, int index,
	size_t offset);

#endif
