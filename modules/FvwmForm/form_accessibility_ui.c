/* This program is free software; you can redistribute it and/or modify
 * it under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "FvwmForm.h"
#include "form_accessibility_ui.h"
#include "libs/log.h"
#include <stdlib.h>
#include <string.h>

/* Item records are startup-owned and never replaced while this process lives.
 * Their list ordinal is a nonreused semantic identity; list entries are not
 * exported as if they shared that stable identity. Bus code holds no Item *. */
static struct
{
	form_accessibility *bridge;
	const char *name;
	bool mapped, focused, retired;
	int x, y;
	bool querying;
	unsigned long query_serial;
} form_accessibility_ui;

static bool form_accessibility_ui_action(void *context, uint32_t id,
	enum form_accessibility_operation operation, int argument)
{
	uint32_t ordinal = 2;

	(void)context;
	if (!form_accessibility_ui.mapped || form_accessibility_ui.retired)
		return false;
	for (Item *p = root_item_ptr; p != NULL; p = p->header.next, ordinal++)
		if (ordinal == id)
			return form_accessibility_control(p, operation, argument);
	return false;
}

void form_accessibility_ui_initialize(const char *name)
{
	form_accessibility_ui.name = name;
	form_accessibility_ui.bridge = form_accessibility_new(
		getenv("DBUS_SESSION_BUS_ADDRESS"),
		form_accessibility_ui_action, NULL);
	if (atexit(form_accessibility_ui_finish) != 0)
		form_accessibility_ui_finish();
}

void form_accessibility_ui_finish(void)
{
	form_accessibility_destroy(form_accessibility_ui.bridge);
	form_accessibility_ui.bridge = NULL;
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

void form_accessibility_ui_service(void)
{
	form_accessibility_node nodes[FORM_ACCESSIBILITY_MAX];
	form_accessibility *bridge = form_accessibility_ui.bridge;
	size_t count = 2;
	uint32_t ordinal = 2;
	uint64_t visible = form_accessibility_ui.mapped ?
		FORM_A11Y_STATE(25) | FORM_A11Y_STATE(30) : 0;
	const char *label = NULL;

	if (bridge == NULL || form_accessibility_state(bridge) ==
	    FORM_A11Y_DISABLED || form_accessibility_state(bridge) ==
	    FORM_A11Y_UNAVAILABLE)
		return;
	if (form_accessibility_ui.retired)
	{
		form_accessibility_service(bridge);
		return;
	}
	nodes[0] = (form_accessibility_node){.id = 0, .parent = 0,
		.role = FORM_A11Y_APPLICATION,
		.name = form_accessibility_ui_name(form_accessibility_ui.name)};
	nodes[1] = (form_accessibility_node){.id = 1, .parent = 0,
		.role = FORM_A11Y_DIALOG,
		.name = form_accessibility_ui_name(CF.title ? CF.title : form_accessibility_ui.name),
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
			    p == CF.cur_input)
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
			node.activate = true;
			node.states |= FORM_A11Y_STATE(41);
			if (p->choice.on)
				node.states |= FORM_A11Y_STATE(4);
			break;
		case I_LIST:
			node.role = FORM_A11Y_LIST;
			node.name = form_accessibility_ui_name(p->header.name);
			node.focus = true;
			node.states |= FORM_A11Y_STATE(11);
			if (form_accessibility_ui.focused && p == CF.cur_list)
				node.states |= FORM_A11Y_STATE(12);
			break;
		default:
			continue;
		}
		if (count == FORM_ACCESSIBILITY_MAX)
		{
			/* Never publish a truncated tree as the complete native UI. */
			form_accessibility_publish(bridge, NULL, 0);
			form_accessibility_service(bridge);
			return;
		}
		nodes[count++] = node;
	}
	if (!form_accessibility_publish(bridge, nodes, count))
		fvwm_debug(__func__, "Native accessibility snapshot refused");
	form_accessibility_service(bridge);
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
