/* This program is free software; you can redistribute it and/or modify it
 * under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "FvwmButtons.h"
#include "buttons_accessibility.h"
#include "keyboard.h"
#include "libs/module_accessibility.h"
#include "libs/log.h"
#include <limits.h>
#include <stdlib.h>

extern int Width, Height;

/* The Form row profile does not enlarge Buttons startup traversal. */
#define BUTTONS_ACCESSIBILITY_MAX 256U

/* Native records live until module teardown. Keep startup traversal identities
 * even for excluded records, so later Title/Enabled changes cannot recycle an
 * accessible path. No bus callback retains an action or title string. */
static struct
{
	form_accessibility *bridge;
	button_info *records[BUTTONS_ACCESSIBILITY_MAX - 2];
	size_t count;
	Bool mapped, retired, declined, querying, query_failed;
	unsigned long query_serial;
	int x, y;
} buttons_accessibility;

static Bool publish(void);

static void decline(const char *reason)
{
	if (buttons_accessibility.declined)
		return;
	buttons_accessibility.declined = True;
	fvwm_debug(__func__, "Optional assistive tree declined: %s", reason);
	form_accessibility_publish(buttons_accessibility.bridge, NULL, 0);
}

static Bool available(void)
{
	enum form_accessibility_status status =
		form_accessibility_state(buttons_accessibility.bridge);

	return !buttons_accessibility.declined &&
		!buttons_accessibility.retired &&
		status != FORM_A11Y_DISABLED && status != FORM_A11Y_UNAVAILABLE;
}

static Bool named_command(const button_info *b)
{
	return buttons_command_button(b) && b->title && b->title[0] &&
		form_accessibility_text(b->title,
			FORM_ACCESSIBILITY_NAME_MAX, NULL);
}

static bool action(void *context, uint32_t id,
	enum form_accessibility_operation operation, int argument)
{
	button_info *b;
	Bool accepted = False;

	(void)context;
	(void)argument;
	if (!available() || !buttons_accessibility.mapped || id < 2 ||
	    (uint64_t)id - 2 >= buttons_accessibility.count)
		return false;
	b = buttons_accessibility.records[id - 2];
	if (!named_command(b) || b->flags.b_Disabled)
		return false;
	if (operation == FORM_A11Y_ACTIVATE)
		accepted = buttons_keyboard_activate(b);
	else if (operation == FORM_A11Y_FOCUS)
		accepted = buttons_keyboard_focus(b);
	/* Publish without bus dispatch: the next queued call must see current
	 * state, including an action's synchronous hide. */
	if (accepted)
		publish();
	return accepted != False;
}

static Bool collect_records(void)
{
	struct
	{
		button_info *container;
		int index;
	} stack[BUTTONS_ACCESSIBILITY_MAX];
	size_t depth = 1, slots = 0;

	stack[0].container = UberButton;
	stack[0].index = 0;
	while (depth)
	{
		button_info *container = stack[depth - 1].container;
		container_info *c = container->c;
		button_info *b;

		/* Bound sparse slots and recursion too: the native iterator can
		 * scan an arbitrarily large sparse grid. */
		if (stack[depth - 1].index == 0)
		{
			if (!c || c->num_buttons < 0 ||
			    c->num_buttons > c->allocated_buttons ||
			    (size_t)c->num_buttons >
			    BUTTONS_ACCESSIBILITY_MAX - 2 - slots ||
			    (c->num_buttons && !c->buttons))
				return False;
			slots += (size_t)c->num_buttons;
		}
		if (stack[depth - 1].index >= c->num_buttons)
		{
			depth--;
			continue;
		}
		b = c->buttons[stack[depth - 1].index++];
		if (!b)
			continue;
		if (b->parent != container || buttons_accessibility.count >=
		    BUTTONS_ACCESSIBILITY_MAX - 2)
			return False;
		buttons_accessibility.records[buttons_accessibility.count] = b;
		buttons_accessibility.count++;
		if (b->flags.b_Container)
		{
			if (depth >= BUTTONS_ACCESSIBILITY_MAX)
				return False;
			stack[depth].container = b;
			stack[depth++].index = 0;
		}
	}
	return True;
}

void buttons_accessibility_initialize(void)
{
	buttons_accessibility.bridge = form_accessibility_new(
		getenv("DBUS_SESSION_BUS_ADDRESS"), action, NULL);
	if (available() && !collect_records())
		decline("startup tree exceeds bounded record/slot capacity");
}

void buttons_accessibility_finish(void)
{
	form_accessibility_destroy(buttons_accessibility.bridge);
	buttons_accessibility.bridge = NULL;
	buttons_accessibility.retired = True;
}

void buttons_accessibility_hide(void)
{
	/* Revoke before XWithdrawWindow, without waiting for UnmapNotify. */
	buttons_accessibility.mapped = False;
	publish();
}

Bool buttons_accessibility_xerror(const XErrorEvent *event)
{
	if (buttons_accessibility.querying && event->error_code == BadWindow &&
	    event->serial == buttons_accessibility.query_serial &&
	    event->resourceid == MyWindow)
	{
		buttons_accessibility.query_failed = True;
		return True;
	}
	return False;
}

void buttons_accessibility_event(const XEvent *event)
{
	Window child;
	int x = 0, y = 0;
	Bool translated;

	if (!available() || event->xany.window != MyWindow)
		return;
	switch (event->type)
	{
	case MapNotify:
		buttons_accessibility.mapped = True;
		break;
	case UnmapNotify:
		buttons_accessibility_hide();
		return;
	case DestroyNotify:
		buttons_accessibility.retired = True;
		buttons_accessibility.mapped = False;
		form_accessibility_publish(buttons_accessibility.bridge,
			NULL, 0);
		return;
	case ConfigureNotify:
	case ReparentNotify:
		break;
	default:
		return;
	}
	if (!buttons_accessibility.mapped)
		return;
	/* The reply is this owned query's barrier. Consume only its expected
	 * BadWindow; retain the existing policy for other errors. */
	buttons_accessibility.query_serial = NextRequest(Dpy);
	buttons_accessibility.query_failed = False;
	buttons_accessibility.querying = True;
	translated = XTranslateCoordinates(Dpy, MyWindow, Root, 0, 0,
		&x, &y, &child);
	buttons_accessibility.querying = False;
	if (translated && !buttons_accessibility.query_failed)
	{
		buttons_accessibility.x = x;
		buttons_accessibility.y = y;
	}
	else
		buttons_accessibility_hide();
}

static Bool publish(void)
{
	form_accessibility_node nodes[BUTTONS_ACCESSIBILITY_MAX];
	size_t count = 2;
	uint64_t visible = buttons_accessibility.mapped ?
		FORM_A11Y_STATE(25) | FORM_A11Y_STATE(30) : 0;

	if (!available())
		return False;
	nodes[0] = (form_accessibility_node){.role = FORM_A11Y_APPLICATION,
		.name = MyName};
	nodes[1] = (form_accessibility_node){.id = 1, .parent = 0,
		.role = FORM_A11Y_FRAME,
		.name = windowname[0] ? windowname : MyName,
		.states = visible, .x = buttons_accessibility.x,
		.y = buttons_accessibility.y, .width = Width, .height = Height};
	for (size_t i = 0; i < buttons_accessibility.count; i++)
	{
		button_info *b = buttons_accessibility.records[i];
		int64_t x, y;
		form_accessibility_node node;

		if (!named_command(b))
			continue;
		x = (int64_t)buttons_accessibility.x + buttonXPos(b, b->n);
		y = (int64_t)buttons_accessibility.y + buttonYPos(b, b->n);
		if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX)
		{
			decline("button screen coordinate overflow");
			return False;
		}
		node = (form_accessibility_node){.id = (uint32_t)i + 2,
			.parent = 1, .role = FORM_A11Y_BUTTON, .name = b->title,
			.x = (int)x, .y = (int)y, .width = buttonWidth(b),
			.height = buttonHeight(b), .states = visible,
			.activate = true,
			.focus = !b->flags.b_Disabled &&
				buttons_keyboard_enabled()};
		if (!b->flags.b_Disabled)
			node.states |= FORM_A11Y_STATE(8) | FORM_A11Y_STATE(24);
		if (node.focus)
			node.states |= FORM_A11Y_STATE(11);
		if (buttons_accessibility.mapped && buttons_is_focused(b))
			node.states |= FORM_A11Y_STATE(12);
		nodes[count++] = node;
	}
	if (!form_accessibility_publish(buttons_accessibility.bridge,
	    nodes, count))
	{
		decline("invalid native snapshot");
		return False;
	}
	return True;
}

void buttons_accessibility_refresh(void)
{
	publish();
}

void buttons_accessibility_service(void)
{
	buttons_accessibility_refresh();
	form_accessibility_service(buttons_accessibility.bridge);
}

int buttons_accessibility_fd(void)
{
	return form_accessibility_fd(buttons_accessibility.bridge);
}

short buttons_accessibility_events(void)
{
	return form_accessibility_events(buttons_accessibility.bridge);
}

int buttons_accessibility_timeout(void)
{
	return form_accessibility_timeout(buttons_accessibility.bridge);
}
