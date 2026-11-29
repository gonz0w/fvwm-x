/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or any later version.
 * Independent Xlib root-style IME diagnostic, with no FVWM dependencies.
 */

#include "config.h"
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <errno.h>
#include <locale.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define XIM_REFERENCE_MAX 4096

static unsigned xim_reference_sequence;
static unsigned char xim_reference_value[XIM_REFERENCE_MAX + 1];
static size_t xim_reference_bytes;
static XIM xim_reference_method;
static XIC xim_reference_context;
static bool xim_reference_running = true;
static bool xim_reference_lost;
static bool xim_reference_closing;
static bool xim_reference_window_destroyed;

static void xim_reference_hex(const unsigned char *text, size_t bytes,
	char *hex)
{
	static const char digits[] = "0123456789abcdef";

	for (size_t i = 0; i < bytes; i++)
	{
		hex[2 * i] = digits[text[i] >> 4];
		hex[2 * i + 1] = digits[text[i] & 15];
	}
	hex[2 * bytes] = '\0';
}

static void xim_reference_snapshot(const char *event)
{
	char hex[2 * XIM_REFERENCE_MAX + 1];

	xim_reference_hex(xim_reference_value, xim_reference_bytes, hex);
	printf("{\"seq\":%u,\"event\":\"%s\",\"valuehex\":\"%s\"}\n",
		++xim_reference_sequence, event, hex);
	fflush(stdout);
}

static void xim_reference_destroyed(XIM method, XPointer client, XPointer call)
{
	(void)method;
	(void)client;
	(void)call;
	xim_reference_method = NULL;
	xim_reference_context = NULL;
	if (xim_reference_closing)
		return;
	xim_reference_lost = true;
	xim_reference_running = false;
	xim_reference_snapshot("im_destroyed");
}

/* Independent strict decoder: this probe must not share Form's policy code.
 * Return bytes in a valid printable scalar; zero refuses malformed/control. */
static size_t xim_reference_scalar(const unsigned char *text, size_t bytes)
{
	uint32_t scalar, minimum;
	size_t count;

	if (bytes == 0)
		return 0;
	if (text[0] < 0x80)
		return text[0] >= 0x20 && text[0] != 0x7f ? 1 : 0;
	if (text[0] >= 0xc2 && text[0] <= 0xdf)
	{
		count = 2; scalar = text[0] & 0x1f; minimum = 0x80;
	}
	else if (text[0] >= 0xe0 && text[0] <= 0xef)
	{
		count = 3; scalar = text[0] & 0x0f; minimum = 0x800;
	}
	else if (text[0] >= 0xf0 && text[0] <= 0xf4)
	{
		count = 4; scalar = text[0] & 7; minimum = 0x10000;
	}
	else
		return 0;
	if (count > bytes)
		return 0;
	for (size_t i = 1; i < count; i++)
	{
		if ((text[i] & 0xc0) != 0x80)
			return 0;
		scalar = (scalar << 6) | (text[i] & 0x3f);
	}
	if (scalar < minimum || scalar > 0x10ffff ||
	    (scalar >= 0xd800 && scalar <= 0xdfff) ||
	    (scalar >= 0x80 && scalar <= 0x9f))
		return 0;
	return count;
}

static bool xim_reference_append(const unsigned char *text, size_t bytes)
{
	if (bytes > XIM_REFERENCE_MAX - xim_reference_bytes)
		return false;
	for (size_t offset = 0; offset < bytes;)
	{
		size_t count = xim_reference_scalar(text + offset, bytes - offset);

		if (count == 0)
			return false;
		offset += count;
	}
	memcpy(xim_reference_value + xim_reference_bytes, text, bytes);
	xim_reference_bytes += bytes;
	xim_reference_value[xim_reference_bytes] = '\0';
	return true;
}

static void xim_reference_key(XKeyEvent *event)
{
	unsigned char text[XIM_REFERENCE_MAX];
	char hex[2 * XIM_REFERENCE_MAX + 1];
	KeySym key = NoSymbol;
	Status status = XLookupNone;
	int bytes = Xutf8LookupString(xim_reference_context, event, (char *)text,
		sizeof(text), &key, &status);
	bool has_text = (status == XLookupChars || status == XLookupBoth) &&
		bytes > 0 && bytes <= (int)sizeof(text);
	bool accepted = false;

	xim_reference_hex(text, has_text ? (size_t)bytes : 0, hex);
	printf("{\"seq\":%u,\"event\":\"lookup\",\"status\":%d,"
		"\"bytes\":%d,\"key\":%lu,\"hex\":\"%s\"}\n",
		++xim_reference_sequence, status, bytes, key, hex);
	if (has_text)
		accepted = xim_reference_append(text, (size_t)bytes);
	if (accepted)
	{
		char value[2 * XIM_REFERENCE_MAX + 1];

		xim_reference_hex(xim_reference_value, xim_reference_bytes, value);
		printf("{\"seq\":%u,\"event\":\"commit\",\"hex\":\"%s\","
			"\"bytes\":%d,\"status\":%d,\"valuehex\":\"%s\"}\n",
			++xim_reference_sequence, hex, bytes, status, value);
	}
	else if ((status == XLookupKeySym || status == XLookupBoth) &&
	    key == XK_BackSpace && xim_reference_bytes != 0)
	{
		do
		{
			xim_reference_bytes--;
		} while (xim_reference_bytes != 0 &&
			(xim_reference_value[xim_reference_bytes] & 0xc0) == 0x80);
		xim_reference_value[xim_reference_bytes] = '\0';
		xim_reference_snapshot("backspace");
	}
	else if (has_text || status == XBufferOverflow)
		xim_reference_snapshot("commit_refused");
	fflush(stdout);
}

static void xim_reference_event(Display *display, Window window)
{
	XEvent event;
	Bool filtered;

	XNextEvent(display, &event);
	filtered = XFilterEvent(&event, None);
	printf("{\"seq\":%u,\"event\":\"filter\",\"type\":%d,"
		"\"filtered\":%d,\"keycode\":%u}\n",
		++xim_reference_sequence, event.type, filtered,
		event.type == KeyPress || event.type == KeyRelease ?
			event.xkey.keycode : 0U);
	fflush(stdout);
	if (filtered || event.xany.window != window ||
	    xim_reference_context == NULL)
		return;
	switch (event.type)
	{
	case FocusIn:
		XSetICFocus(xim_reference_context);
		break;
	case FocusOut:
		XUnsetICFocus(xim_reference_context);
		break;
	case KeyPress:
		xim_reference_key(&event.xkey);
		break;
	case DestroyNotify:
		xim_reference_window_destroyed = true;
		xim_reference_running = false;
		break;
	default:
		break;
	}
}

static void xim_reference_stdin(void)
{
	static char command[64];
	static size_t used;
	char input[128];
	ssize_t bytes = read(STDIN_FILENO, input, sizeof(input));

	if (bytes <= 0)
	{
		if (bytes == 0 || errno != EINTR)
			xim_reference_running = false;
		return;
	}
	for (ssize_t i = 0; i < bytes; i++)
	{
		if (input[i] == '\n')
		{
			command[used] = '\0';
			if (strcmp(command, "snapshot") == 0)
				xim_reference_snapshot("snapshot");
			else if (strcmp(command, "quit") == 0)
				xim_reference_running = false;
			else
				xim_reference_snapshot("invalid_command");
			used = 0;
		}
		else if (used < sizeof(command) - 1)
			command[used++] = input[i];
	}
}

int main(void)
{
	Display *display = NULL;
	Window window = None;
	XIMStyles *styles = NULL;
	XIMStyle style = 0;
	XIMCallback destroyed = {NULL, xim_reference_destroyed};
	long filter = 0;
	int result = 1;

	if (setlocale(LC_CTYPE, "") == NULL || !XSupportsLocale() ||
	    XSetLocaleModifiers("") == NULL)
	{
		fprintf(stderr, "XimReference: unsupported locale/modifiers\n");
		return 1;
	}
	display = XOpenDisplay(NULL);
	if (display == NULL)
	{
		fprintf(stderr, "XimReference: cannot open display\n");
		return 1;
	}
	window = XCreateSimpleWindow(display, DefaultRootWindow(display),
		20, 20, 320, 100, 0, 0, WhitePixel(display, DefaultScreen(display)));
	XStoreName(display, window, "XimReference");
	xim_reference_method = XOpenIM(display, NULL, NULL, NULL);
	if (xim_reference_method == NULL ||
	    XSetIMValues(xim_reference_method, XNDestroyCallback, &destroyed,
	    NULL) != NULL || XGetIMValues(xim_reference_method,
	    XNQueryInputStyle, &styles, NULL) != NULL || styles == NULL)
	{
		fprintf(stderr, "XimReference: cannot open/query input method\n");
		goto done;
	}
	for (unsigned short i = 0; i < styles->count_styles; i++)
		if (styles->supported_styles[i] ==
		    (XIMPreeditNothing | XIMStatusNothing))
			style = styles->supported_styles[i];
	if (style == 0)
	{
		fprintf(stderr, "XimReference: root input style unavailable\n");
		goto done;
	}
	xim_reference_context = XCreateIC(xim_reference_method,
		XNInputStyle, style, XNClientWindow, window,
		XNFocusWindow, window, NULL);
	if (xim_reference_context == NULL ||
	    XGetICValues(xim_reference_context, XNFilterEvents, &filter,
	    NULL) != NULL)
	{
		fprintf(stderr, "XimReference: cannot create/query input context\n");
		goto done;
	}
	XSelectInput(display, window, KeyPressMask | KeyReleaseMask |
		FocusChangeMask | StructureNotifyMask | filter);
	XMapWindow(display, window);
	XFlush(display);
	printf("{\"seq\":%u,\"event\":\"ready\",\"window\":%lu,"
		"\"style\":%lu}\n", ++xim_reference_sequence, window, style);
	fflush(stdout);
	while (xim_reference_running)
	{
		struct pollfd fds[] = {
			{ConnectionNumber(display), POLLIN, 0},
			{STDIN_FILENO, POLLIN, 0}
		};
		int count;

		/* Drain queued X events before a nondestructive stdin snapshot. */
		for (unsigned serviced = 0; serviced < 64 &&
		    xim_reference_running && XPending(display); serviced++)
			xim_reference_event(display, window);
		if (!xim_reference_running)
			break;
		count = poll(fds, 2, XPending(display) ? 0 : -1);
		if (count < 0)
		{
			if (errno == EINTR)
				continue;
			fprintf(stderr, "XimReference: poll failed\n");
			goto done;
		}
		if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
			goto done;
		if (fds[1].revents & (POLLIN | POLLHUP | POLLERR))
			xim_reference_stdin();
	}
	xim_reference_snapshot("exit");
	result = xim_reference_lost ? 2 : 0;
done:
	xim_reference_closing = true;
	if (styles != NULL)
		XFree(styles);
	if (xim_reference_context != NULL)
		XDestroyIC(xim_reference_context);
	if (xim_reference_method != NULL)
		XCloseIM(xim_reference_method);
	if (window != None && !xim_reference_window_destroyed)
		XDestroyWindow(display, window);
	XCloseDisplay(display);
	return result;
}
