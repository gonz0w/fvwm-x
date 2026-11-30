/* This program is free software; you can redistribute it and/or modify
 * it under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "FvwmForm.h"
#include "form_accessibility_ui.h"
#include "libs/log.h"
#include "libs/safemalloc.h"
#include <stdlib.h>
#include <string.h>

/* Items are startup-owned; their ordinals never change. Each list generation
 * owns a separately allocated row-ID range. Bus code holds no Item pointers. */
typedef struct
{
	Item *item;
	form_accessibility_row_set ids;
} form_accessibility_ui_rows;

static struct
{
	form_accessibility *bridge;
	const char *name;
	bool mapped, focused, retired, declined;
	int x, y;
	bool querying;
	unsigned long query_serial;
	uint64_t next_row_id;
	unsigned int lists;
	form_accessibility_ui_rows rows[FORM_ACCESSIBILITY_CONTROLS_MAX];
	form_accessibility_node *scratch;
} form_accessibility_ui;

static bool form_accessibility_ui_publish(void);

static bool form_accessibility_ui_action(void *context, uint32_t id,
	enum form_accessibility_operation operation, int argument)
{
	uint32_t ordinal = 2;

	(void)context;
	if (!form_accessibility_ui.mapped || form_accessibility_ui.retired ||
	    form_accessibility_ui.declined)
		return false;
	for (Item *p = root_item_ptr; p != NULL; p = p->header.next, ordinal++)
		if (ordinal == id)
		{
			if (operation == FORM_A11Y_SELECT || operation == FORM_A11Y_DESELECT)
				return false;
			if (operation == FORM_A11Y_SELECT_ALL ||
			    operation == FORM_A11Y_CLEAR_SELECTION)
			{
				bool current = false;

				for (unsigned int i = 0; i < form_accessibility_ui.lists; i++)
				{
					const form_accessibility_ui_rows *rows =
						&form_accessibility_ui.rows[i];

					if (rows->item == p && rows->ids.parent == id &&
					    rows->ids.generation == p->list.state->generation &&
					    rows->ids.count == p->list.state->count)
						current = true;
				}
				if (!current)
					return false;
			}
			bool accepted = form_accessibility_control(p, operation, argument);

			if (accepted)
				form_accessibility_ui_publish();
			return accepted;
		}
	for (unsigned int i = 0; i < form_accessibility_ui.lists; i++)
	{
		form_accessibility_ui_rows *rows = &form_accessibility_ui.rows[i];
		form_list_state *state = rows->item->list.state;
		int index;

		if (!form_accessibility_row_resolve(&rows->ids, id,
		    state->generation, state->count, &index))
			continue;
		if (operation == FORM_A11Y_FOCUS)
		{
			if (!rows->item->list.entries[index].label[0])
				return false;
			operation = FORM_A11Y_ROW_FOCUS;
		}
		if (operation != FORM_A11Y_ROW_FOCUS && operation != FORM_A11Y_SELECT &&
		    operation != FORM_A11Y_DESELECT)
			return false;
		bool accepted = form_accessibility_control(rows->item, operation, index);

		if (accepted)
			form_accessibility_ui_publish();
		return accepted;
	}
	return false;
}

void form_accessibility_ui_initialize(const char *name)
{
	form_accessibility_ui.name = name;
	form_accessibility_ui.bridge = form_accessibility_new(
		getenv("DBUS_SESSION_BUS_ADDRESS"),
		form_accessibility_ui_action, NULL);
	form_accessibility_ui.next_row_id = 2;
	for (Item *p = root_item_ptr; p != NULL; p = p->header.next)
	{
		if (form_accessibility_ui.next_row_id > UINT32_MAX)
		{
			form_accessibility_ui.declined = true;
			break;
		}
		form_accessibility_ui.next_row_id++;
	}
	if (form_accessibility_ui.declined)
	{
		fvwm_debug(__func__, "Optional assistive identity space exhausted");
		form_accessibility_publish(form_accessibility_ui.bridge, NULL, 0);
	}
	if (atexit(form_accessibility_ui_finish) != 0)
		form_accessibility_ui_finish();
}

void form_accessibility_ui_finish(void)
{
	form_accessibility_destroy(form_accessibility_ui.bridge);
	form_accessibility_ui.bridge = NULL;
	free(form_accessibility_ui.scratch);
	form_accessibility_ui.scratch = NULL;
}

void form_accessibility_ui_hide(void)
{
	form_accessibility_ui.mapped = false;
	form_accessibility_ui.focused = false;
}

bool form_accessibility_ui_xerror(const XErrorEvent *event)
{
	/* The coordinate reply is an ordering barrier. Only its own expected
	 * stale-frame error is consumed; unrelated asynchronous errors retain
	 * the module's existing policy. No worker issues X requests. */
	return form_accessibility_ui.querying && event->error_code == BadWindow &&
		event->serial == form_accessibility_ui.query_serial &&
		event->resourceid == CF.frame;
}

void form_accessibility_ui_event(const XEvent *event)
{
	Window child;

	if (event->xany.window != CF.frame ||
	    form_accessibility_ui.bridge == NULL)
		return;
	switch (event->type)
	{
	case MapNotify:
		form_accessibility_ui.mapped = true;
		break;
	case UnmapNotify:
		form_accessibility_ui.mapped = false;
		form_accessibility_ui.focused = false;
		break;
	case DestroyNotify:
		form_accessibility_ui.retired = true;
		form_accessibility_ui.mapped = false;
		form_accessibility_publish(form_accessibility_ui.bridge, NULL, 0);
		break;
	case FocusIn:
		form_accessibility_ui.focused = true;
		break;
	case FocusOut:
		form_accessibility_ui.focused = false;
		break;
	case ConfigureNotify:
	case ReparentNotify:
		break;
	default:
		return;
	}
	if (form_accessibility_ui.mapped)
	{
		int x = 0, y = 0;
		Bool found;

		form_accessibility_ui.query_serial = NextRequest(dpy);
		form_accessibility_ui.querying = true;
		found = XTranslateCoordinates(dpy, CF.frame, root, 0, 0,
			&x, &y, &child);
		form_accessibility_ui.querying = false;
		if (found)
		{
			form_accessibility_ui.x = x;
			form_accessibility_ui.y = y;
		}
		else
			form_accessibility_ui_hide();
	}
}

static const char *form_accessibility_ui_name(const char *name)
{
	return form_accessibility_text(name, FORM_ACCESSIBILITY_NAME_MAX, NULL) ?
		name : "";
}

static bool form_accessibility_ui_decline(const char *reason)
{
	if (!form_accessibility_ui.declined)
	{
		form_accessibility_ui.declined = true;
		fvwm_debug(__func__, "Optional assistive tree declined: %s", reason);
		form_accessibility_publish(form_accessibility_ui.bridge, NULL, 0);
	}
	return false;
}

static bool form_accessibility_ui_publish(void)
{
	form_accessibility_node *nodes;
	form_accessibility *bridge = form_accessibility_ui.bridge;
	size_t count = 2, controls = 2, total_rows = 0;
	uint32_t ordinal = 2;
	unsigned int list_index = 0;
	uint64_t visible = form_accessibility_ui.mapped ?
		FORM_A11Y_STATE(25) | FORM_A11Y_STATE(30) : 0;
	const char *label = NULL;

	if (form_accessibility_ui.declined || bridge == NULL ||
	    form_accessibility_state(bridge) ==
	    FORM_A11Y_DISABLED || form_accessibility_state(bridge) ==
	    FORM_A11Y_UNAVAILABLE)
		return false;
	if (form_accessibility_ui.retired)
	{
		return false;
	}
	if (form_accessibility_ui.scratch == NULL)
		form_accessibility_ui.scratch = fxcalloc(FORM_ACCESSIBILITY_MAX,
			sizeof(*form_accessibility_ui.scratch));
	nodes = form_accessibility_ui.scratch;
	nodes[0] = (form_accessibility_node){.id = 0, .parent = 0,
		.role = FORM_A11Y_APPLICATION,
		.name = form_accessibility_ui_name(form_accessibility_ui.name)};
	nodes[1] = (form_accessibility_node){.id = 1, .parent = 0,
		.role = FORM_A11Y_DIALOG,
		.name = form_accessibility_ui_name(CF.title ? CF.title :
			form_accessibility_ui.name),
		.states = visible | (form_accessibility_ui.focused ?
			FORM_A11Y_STATE(1) : 0),
		.x = form_accessibility_ui.x, .y = form_accessibility_ui.y,
		.width = CF.max_width, .height = CF.total_height};
	for (Item *p = root_item_ptr; p != NULL; p = p->header.next, ordinal++)
	{
		form_accessibility_node node = {.id = ordinal, .parent = 1,
			.name = "", .states = visible | FORM_A11Y_STATE(8) |
				FORM_A11Y_STATE(24),
			.x = form_accessibility_ui.x + p->header.pos_x,
			.y = form_accessibility_ui.y + p->header.pos_y,
			.width = p->header.size_x, .height = p->header.size_y};
		int characters;

		switch (p->type)
		{
		case I_TEXT:
			node.role = FORM_A11Y_LABEL;
			node.name = form_accessibility_ui_name(p->text.value);
			label = node.name;
			break;
		case I_INPUT:
			node.role = FORM_A11Y_TEXT;
			node.name = label != NULL && *label != '\0' ? label :
				form_accessibility_ui_name(p->header.name);
			label = NULL;
			node.focus = true;
			node.states |= FORM_A11Y_STATE(11) | FORM_A11Y_STATE(26);
			if (p->input.read_only)
				node.states |= FORM_A11Y_STATE(43);
			else
				node.states |= FORM_A11Y_STATE(7);
			if (form_accessibility_text(p->input.value,
			    FORM_ACCESSIBILITY_TEXT_MAX, &characters))
			{
				node.text = p->input.value;
				node.caret = p == CF.cur_input ? CF.rel_cursor : 0;
				node.set_caret = true;
			}
			if (form_accessibility_ui.focused && CF.cur_list == NULL &&
			    CF.cur_choice == NULL && p == CF.cur_input)
				node.states |= FORM_A11Y_STATE(12);
			break;
		case I_BUTTON:
			node.role = FORM_A11Y_BUTTON;
			node.name = form_accessibility_ui_name(p->button.text);
			node.activate = !p->button.command_refused;
			if (!node.activate)
				node.states &= ~(FORM_A11Y_STATE(8) | FORM_A11Y_STATE(24));
			break;
		case I_CHOICE:
			node.role = p->choice.sel->selection.key == IS_SINGLE ?
				FORM_A11Y_RADIO_BUTTON : FORM_A11Y_CHECK_BOX;
			node.name = form_accessibility_ui_name(p->choice.text);
			node.activate = node.focus = true;
			node.states |= FORM_A11Y_STATE(11);
			if (form_accessibility_ui.focused && p == CF.cur_choice)
				node.states |= FORM_A11Y_STATE(12);
			node.states |= FORM_A11Y_STATE(41);
			if (p->choice.on)
				node.states |= FORM_A11Y_STATE(4);
			break;
		case I_LIST:
			node.role = FORM_A11Y_LIST;
			node.name = label != NULL && *label != '\0' ? label :
				form_accessibility_ui_name(p->header.name);
			label = NULL;
			node.focus = true;
			node.selection = true;
			node.states |= FORM_A11Y_STATE(11) | FORM_A11Y_STATE(18);
			if (form_accessibility_ui.focused && CF.cur_choice == NULL &&
			    p == CF.cur_list)
				node.states |= FORM_A11Y_STATE(12);
			break;
		default:
			continue;
		}
		if (controls == FORM_ACCESSIBILITY_CONTROLS_MAX ||
		    count == FORM_ACCESSIBILITY_MAX)
			return form_accessibility_ui_decline("control/node limit");
		controls++;
		nodes[count++] = node;
		if (p->type == I_LIST)
		{
			form_list_state *state = p->list.state;
			int columns = form_list_columns(state);
			int cell_width = (p->header.size_x - 2 * BOX_SPC - LIST_GUTTER) /
				columns;
			form_accessibility_ui_rows *rows;

			if (state->count < 0 || (size_t)state->count >
			    FORM_ACCESSIBILITY_ROWS_MAX - total_rows || cell_width < 1 ||
			    p->list.row_height < 1 ||
			    list_index == FORM_ACCESSIBILITY_CONTROLS_MAX)
				return form_accessibility_ui_decline("list row limit/geometry");
			total_rows += (size_t)state->count;
			rows = &form_accessibility_ui.rows[list_index++];
			rows->item = p;
			if (!form_accessibility_row_prepare(&rows->ids,
			    &form_accessibility_ui.next_row_id, node.id,
			    state->generation, state->count))
				return form_accessibility_ui_decline("row identity exhaustion");
			for (int index = 0; index < state->count; index++)
			{
				int cell = index - state->top;
				const char *name = form_accessibility_ui_name(
					p->list.entries[index].label);
				form_accessibility_node row = {
					.id = rows->ids.first_id + (unsigned)index,
					.parent = node.id, .role = FORM_A11Y_LIST_ITEM,
					.name = name, .focus = name[0] != '\0',
					.states = (visible & ~FORM_A11Y_STATE(25)) |
						FORM_A11Y_STATE(8) | FORM_A11Y_STATE(22) |
						FORM_A11Y_STATE(24), .x = -1, .y = -1};

				if (row.focus)
					row.states |= FORM_A11Y_STATE(11);
				if (state->bits[index / 8] & (1u << (index % 8)))
					row.states |= FORM_A11Y_STATE(23);
				if (form_accessibility_ui.focused && CF.cur_choice == NULL &&
				    p == CF.cur_list &&
				    index == state->focus)
					row.states |= FORM_A11Y_STATE(12);
				if (cell >= 0 && cell / columns < state->rows)
				{
					row.x = node.x + BOX_SPC +
						(cell % columns) * cell_width;
					row.y = node.y + BOX_SPC +
						(cell / columns) * p->list.row_height;
					row.width = cell_width;
					row.height = p->list.row_height;
					row.states |= visible & FORM_A11Y_STATE(25);
				}
				nodes[count++] = row;
			}
		}
	}
	form_accessibility_ui.lists = list_index;
	if (!form_accessibility_publish(bridge, nodes, count))
		return form_accessibility_ui_decline("snapshot admission");
	return true;
}

void form_accessibility_ui_service(void)
{
	form_accessibility_ui_publish();
	form_accessibility_service(form_accessibility_ui.bridge);
}

int form_accessibility_ui_fd(void)
{
	return form_accessibility_fd(form_accessibility_ui.bridge);
}

short form_accessibility_ui_events(void)
{
	return form_accessibility_events(form_accessibility_ui.bridge);
}

int form_accessibility_ui_timeout(void)
{
	return form_accessibility_timeout(form_accessibility_ui.bridge);
}
