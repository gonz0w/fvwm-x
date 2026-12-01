#ifndef FVWM_EVAL_SHAPED_RUN_H
#define FVWM_EVAL_SHAPED_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <pango/pangoxft.h>

#define SHAPED_RUN_LIMIT 8192

struct shaped_run;
enum shaped_mode { SHAPED_NATURAL, SHAPED_WRAP, SHAPED_ELLIPSIS };

/* Preserve backend affinity: trailing is a scalar count, not bytes or glyphs.
 * edge retains Pango's off-layout sentinel (-1 beginning, +1 end). */
struct shaped_position
{
	int byte_index, trailing_chars, edge;
	size_t byte_offset;
	bool inside;
};

bool shaped_run_valid(const unsigned char *text, size_t bytes);
struct shaped_run *shaped_run_new(PangoContext *context, const char *font,
	int pixel_size, const unsigned char *text, size_t bytes);
void shaped_run_free(struct shaped_run *run);
/* Failed replacements/edits preserve the old literal bytes and layout. */
bool shaped_run_replace(struct shaped_run *run, const unsigned char *text,
	size_t bytes);
const unsigned char *shaped_run_text(const struct shaped_run *run);
size_t shaped_run_bytes(const struct shaped_run *run);
size_t shaped_run_scalars(const struct shaped_run *run);
bool shaped_run_boundary(struct shaped_run *run, size_t byte);
bool shaped_run_position(struct shaped_run *run, size_t byte,
	struct shaped_position *position);
bool shaped_run_hit(struct shaped_run *run, int x_pixel, int y_pixel,
	struct shaped_position *position);
bool shaped_run_move(struct shaped_run *run, struct shaped_position old,
	int direction, struct shaped_position *position);
bool shaped_run_backspace(struct shaped_run *run, size_t *byte);
bool shaped_run_insert(struct shaped_run *run, size_t *byte,
	const unsigned char *text, size_t bytes);
/* Rectangles use Pango units; canonical strong/weak carets omit line affinity.
 * line/line_x preserve the raw index+trailing side separately. */
bool shaped_run_cursor(struct shaped_run *run, struct shaped_position position,
	PangoRectangle *strong, PangoRectangle *weak, int *line, int *line_x);
bool shaped_run_mode(struct shaped_run *run, enum shaped_mode mode, int width);
void shaped_run_draw(struct shaped_run *run, XftDraw *draw, XftColor *color,
	int x_pixel, int y_pixel);
/* Borrowed for readonly metrics/font inspection; never mutate or unref it. */
PangoLayout *shaped_run_layout(struct shaped_run *run);

#endif
