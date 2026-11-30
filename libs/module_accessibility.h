#ifndef FVWM_MODULE_ACCESSIBILITY_H
#define FVWM_MODULE_ACCESSIBILITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FORM_ACCESSIBILITY_CONTROLS_MAX 256U
#define FORM_ACCESSIBILITY_ROWS_MAX 4096U
#define FORM_ACCESSIBILITY_MAX \
	(FORM_ACCESSIBILITY_CONTROLS_MAX + FORM_ACCESSIBILITY_ROWS_MAX)
#define FORM_ACCESSIBILITY_STRINGS_MAX (2U * 1024U * 1024U)
#define FORM_ACCESSIBILITY_NAME_MAX 1024U
#define FORM_ACCESSIBILITY_TEXT_MAX 4096U
#define FORM_ACCESSIBILITY_ROOT "/org/a11y/atspi/accessible/root"

/* AT-SPI role numbers and state bit positions are wire constants, independent
 * of libatspi. Do not claim a state unsupported by the native control. */
enum form_accessibility_role
{
	FORM_A11Y_CHECK_BOX = 7, FORM_A11Y_DIALOG = 16,
	FORM_A11Y_FRAME = 23,
	FORM_A11Y_LABEL = 29, FORM_A11Y_LIST = 31,
	FORM_A11Y_LIST_ITEM = 32, FORM_A11Y_BUTTON = 43,
	FORM_A11Y_RADIO_BUTTON = 44, FORM_A11Y_TEXT = 61,
	FORM_A11Y_APPLICATION = 75
};
#define FORM_A11Y_STATE(bit) (UINT64_C(1) << (bit))
enum form_accessibility_operation
{
	FORM_A11Y_ACTIVATE, FORM_A11Y_FOCUS, FORM_A11Y_CARET,
	FORM_A11Y_SELECT, FORM_A11Y_DESELECT, FORM_A11Y_SELECT_ALL,
	FORM_A11Y_CLEAR_SELECTION, FORM_A11Y_ROW_FOCUS
};

typedef struct
{
	uint32_t id, parent, role;
	uint64_t states;
	int x, y, width, height; /* Actual screen pixels, including scale. */
	const char *name;
	/* NULL declines Text; invalid UTF-8 must never be exported as text. */
	const char *text;
	int caret;
	bool activate, focus, set_caret, selection;
} form_accessibility_node;

/* A published list generation owns one never-reused contiguous row-ID range.
 * next_id is uint64_t so UINT32_MAX+1 represents exhausted identity space. */
typedef struct
{
	uint32_t parent, first_id;
	int generation, count;
} form_accessibility_row_set;

bool form_accessibility_row_prepare(form_accessibility_row_set *rows,
	uint64_t *next_id, uint32_t parent, int generation, int count);
/* Reject a stale generation/count before interpreting its row index. */
bool form_accessibility_row_resolve(const form_accessibility_row_set *rows,
	uint32_t id, int generation, int count, int *index);

typedef struct form_accessibility form_accessibility;
typedef bool (*form_accessibility_action)(void *context, uint32_t id,
	enum form_accessibility_operation operation, int argument);

enum form_accessibility_status
{
	FORM_A11Y_DISABLED, FORM_A11Y_STARTING, FORM_A11Y_EMBEDDING,
	FORM_A11Y_READY, FORM_A11Y_UNAVAILABLE
};

/* Pure admission helpers, also available without the optional bus profile. */
bool form_accessibility_text(const char *text, size_t limit, int *characters);
bool form_accessibility_range(const char *text, int start, int end,
	size_t *first_byte, size_t *bytes);
bool form_accessibility_path(const char *path, uint32_t *id);
bool form_accessibility_nodes(const form_accessibility_node *nodes,
	size_t count);

/* One bootstrap only. The worker borrows no native UI/X data and owns its
 * lifetime if abandoned. Destruction never joins it or waits for optional
 * services.
 * All other calls and action callbacks belong exclusively to the UI thread.
 * Callbacks may publish a new snapshot, but must not destroy this adapter. */
form_accessibility *form_accessibility_new(const char *session_address,
	form_accessibility_action action, void *context);
void form_accessibility_destroy(form_accessibility *accessibility);
/* Copy a complete tree: root is id=0,parent=0,role=APPLICATION; parents precede
 * children. IDs must never be reused for a different control in this process.
 * Admission bounds row/control counts, individual strings and aggregate copies.
 * Methods/actions use the newest accepted tree immediately; ordered notifications
 * may retain a from/to transition and one newer current tree. A further distinct
 * publication retires export rather than dropping a partially emitted transition.
 * An empty tree revokes all controls immediately. Invalid publication likewise
 * makes the optional service unavailable rather than exporting stale UI. */
bool form_accessibility_publish(form_accessibility *accessibility,
	const form_accessibility_node *nodes, size_t count);
void form_accessibility_service(form_accessibility *accessibility);
int form_accessibility_fd(const form_accessibility *accessibility);
short form_accessibility_events(const form_accessibility *accessibility);
/* -1 means no deadline. Otherwise combine with the existing poll timeout. */
int form_accessibility_timeout(const form_accessibility *accessibility);
enum form_accessibility_status form_accessibility_state(
	const form_accessibility *accessibility);

#endif
