#ifndef FVWM_FORM_LIST_H
#define FVWM_FORM_LIST_H
#include <stdbool.h>
#include <stddef.h>
#define FORM_LIST_MAX 4096
#define FORM_LIST_SELECTED 256
#define FORM_LIST_BYTES (FORM_LIST_MAX / 8)
#define FORM_LIST_PACKET_MAX (FORM_LIST_BYTES + 6)
enum form_list_icon
{
  FORM_ICON_NONE, FORM_ICON_FILE, FORM_ICON_DIRECTORY,
  FORM_ICON_LINK, FORM_ICON_OTHER
};
bool form_list_parse_icon(const char *text, enum form_list_icon *icon);
/* Indices belong to one published generation, never to filenames. */
typedef struct {
	int count, rows, columns, top, focus, anchor, selected;
	int generation; /* zero keeps the legacy packet format */
	bool refused;
	unsigned char bits[FORM_LIST_BYTES];
} form_list_state;
bool form_list_number(const char *text, int maximum, int *value);
bool form_list_add(form_list_state *state, bool selected);
int form_list_columns(const form_list_state *state);
int form_list_lines(const form_list_state *state);
bool form_list_extend(form_list_state *state, int index);
bool form_list_toggle(form_list_state *state, int index);
enum form_list_selection_operation
{
	FORM_LIST_SELECT, FORM_LIST_DESELECT, FORM_LIST_SELECT_ALL, FORM_LIST_CLEAR
};
/* Add/remove are idempotent. Refusal is atomic; clear/remove preserve focus,
 * anchor and viewport. Selecting one child uses native focus/reveal policy. */
bool form_list_selection(form_list_state *state,
	enum form_list_selection_operation operation, int index);
void form_list_focus(form_list_state *state, int index);
bool form_list_focus_version(form_list_state *state, int generation, int index);
void form_list_scroll(form_list_state *state, int amount);
/* Reflow preserves entry identity, selection, focus and snapshot generation. */
bool form_list_viewport(form_list_state *state, int rows, int columns);
/* Publish layout under the same generation rules as a snapshot update. */
bool form_list_layout(form_list_state *state, int expected, int generation,
	int rows, int columns);
size_t form_list_packet(const form_list_state *state,
	unsigned char packet[FORM_LIST_PACKET_MAX]);

/* Source ordinals are one-based; zero admits a new, unselected entry.
 * The owner supplies the identity mapping, independently of display labels. */
typedef struct {
	int expected, generation, count, source_count;
	bool refused;
	int sources[FORM_LIST_MAX];
	unsigned char choices[FORM_LIST_MAX];
	unsigned char used[FORM_LIST_BYTES];
} form_list_update;
bool form_list_update_begin(form_list_update *update,
	const form_list_state *state, int expected, int generation);
enum form_list_choice { FORM_LIST_KEEP, FORM_LIST_ON, FORM_LIST_OFF };
bool form_list_update_add(form_list_update *update, int source);
bool form_list_update_add_choice(form_list_update *update, int source,
	enum form_list_choice choice);
bool form_list_status_token(const char *text, char token[65], bool *selection);
/* A watch is list-local and survives silent publication/layout changes. */
typedef struct {
	char token[65];
	bool outstanding;
} form_list_watch;
bool form_list_watch_begin(form_list_watch *watch,
	const form_list_state *state, const char *text);
/* Call only around interactive operations; compare fields, never padding. */
bool form_list_watch_changed(form_list_watch *watch,
	const form_list_state *before, const form_list_state *after);
/* Validate an exact subscription and request without rearming it. The owner
 * clears outstanding only after reporting the current snapshot successfully. */
bool form_list_watch_request(const form_list_watch *watch,
	const form_list_state *state, const char *text, char request[65]);
bool form_list_update_commit(form_list_state *state,
	const form_list_update *update);
#endif
