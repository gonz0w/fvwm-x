/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or any later version.
 * Diagnostic LD_PRELOAD shim; never part of an installed module.
 */

#include "config.h"
#include <X11/Xlib.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define XIM_TRACE_BYTES (1024U * 1024U)
#define XIM_TRACE_RECORDS 4096U
#define XIM_TRACE_HEX 64U

/* The selected Form keeps Xlib on its UI thread. One bounded write per record
 * goes only to a newly created regular fixture file, never a pipe/consumer.
 * File I/O can still perturb timing; this is diagnostic, not acceptance. */
static int xim_trace_fd = -2;
static unsigned xim_trace_records;
static size_t xim_trace_bytes;
static bool xim_trace_stopped;
static atomic_flag xim_trace_busy = ATOMIC_FLAG_INIT;
static atomic_uint xim_trace_concurrent_skips;

static void xim_trace_open(void)
{
	const char *path = getenv("FVWM_XIM_TRACE_FILE");
	struct stat st;

	xim_trace_fd = -1;
	if (path == NULL || path[0] == '\0')
		return;
	xim_trace_fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC |
		O_NOFOLLOW | O_NONBLOCK, 0600);
	if (xim_trace_fd >= 0 &&
	    (fstat(xim_trace_fd, &st) != 0 || !S_ISREG(st.st_mode)))
	{
		close(xim_trace_fd);
		xim_trace_fd = -1;
	}
}

static void xim_trace_emit(const char *event, const char *format, ...)
{
	char fields[1024], line[1280];
	va_list args;
	int count, saved_errno = errno;
	ssize_t written;
	struct timespec now;
	uint64_t monotonic = 0;
	bool clock_ok;

	/* Never wait for another tracing thread. The product confines Xlib to
	 * its UI thread; report any unexpected concurrent/reentrant omissions. */
	if (atomic_flag_test_and_set_explicit(&xim_trace_busy,
	    memory_order_acquire))
	{
		atomic_fetch_add_explicit(&xim_trace_concurrent_skips, 1,
			memory_order_relaxed);
		return;
	}
	if (xim_trace_stopped)
		goto done;
	clock_ok = clock_gettime(CLOCK_MONOTONIC, &now) == 0;
	if (clock_ok)
		monotonic = (uint64_t)now.tv_sec * UINT64_C(1000000000) +
			(uint64_t)now.tv_nsec;
	if (xim_trace_fd == -2)
		xim_trace_open();
	if (xim_trace_fd < 0)
		goto done;
	va_start(args, format);
	count = vsnprintf(fields, sizeof(fields), format, args);
	va_end(args);
	if (count < 0 || (size_t)count >= sizeof(fields))
		goto truncate;
	count = snprintf(line, sizeof(line),
		"{\"seq\":%u,\"event\":\"%s\",\"monotonic_ns\":%" PRIu64 ","
		"\"clock_ok\":%s,\"concurrent_skips\":%u%s}\n",
		xim_trace_records + 1, event,
		monotonic, clock_ok ? "true" : "false",
		atomic_load_explicit(&xim_trace_concurrent_skips,
			memory_order_relaxed), fields);
	if (count < 0 || (size_t)count >= sizeof(line) ||
	    xim_trace_records >= XIM_TRACE_RECORDS - 1 ||
	    (size_t)count + 160 > XIM_TRACE_BYTES - xim_trace_bytes)
		goto truncate;
	written = write(xim_trace_fd, line, (size_t)count);
	if (written != count)
	{
		/* Do not retry I/O in the observed application's event loop. */
		xim_trace_stopped = true;
		goto done;
	}
	xim_trace_records++;
	xim_trace_bytes += (size_t)count;
	goto done;
truncate:
	count = snprintf(line, sizeof(line),
		"{\"seq\":%u,\"event\":\"truncated\","
		"\"record_limit\":%u,\"byte_limit\":%u,"
		"\"monotonic_ns\":%" PRIu64 "}\n",
		xim_trace_records + 1, XIM_TRACE_RECORDS, XIM_TRACE_BYTES, monotonic);
	if (count > 0 && (size_t)count <=
	    XIM_TRACE_BYTES - xim_trace_bytes)
		(void)write(xim_trace_fd, line, (size_t)count);
	xim_trace_stopped = true;
done:
	atomic_flag_clear_explicit(&xim_trace_busy, memory_order_release);
	errno = saved_errno;
}

static void xim_trace_symbol(const char *name, void *target, size_t size)
{
	int saved_errno = errno;
	void *symbol = dlsym(RTLD_NEXT, name);

	if (symbol == NULL || size != sizeof(symbol))
	{
		xim_trace_emit("missing_symbol", ",\"symbol\":\"%s\"", name);
		_exit(127);
	}
	/* POSIX dlsym permits function pointers; memcpy avoids aliasing casts. */
	memcpy(target, &symbol, size);
	errno = saved_errno;
}

static void xim_trace_hex(const char *text, size_t bytes,
	char hex[2 * XIM_TRACE_HEX + 1])
{
	static const char digits[] = "0123456789abcdef";

	if (bytes > XIM_TRACE_HEX)
		bytes = XIM_TRACE_HEX;
	for (size_t i = 0; i < bytes; i++)
	{
		unsigned char byte = (unsigned char)text[i];

		hex[2 * i] = digits[byte >> 4];
		hex[2 * i + 1] = digits[byte & 15];
	}
	hex[2 * bytes] = '\0';
}

static void xim_trace_event(const char *name, const XEvent *event,
	Window window, int result, Bool propagate, long mask)
{
	bool key = event != NULL &&
		(event->type == KeyPress || event->type == KeyRelease);
	bool message = event != NULL && event->type == ClientMessage;
	bool focus = event != NULL &&
		(event->type == FocusIn || event->type == FocusOut);
	char payload[2 * XIM_TRACE_HEX + 1];
	unsigned long data32[5] = {0};

	/* data.b captures twenty host-layout bytes. For format 32, Xlib expands
	 * each wire CARD32 into a host long; also retain all five logical words
	 * so a 64-bit host does not hide the last two fields behind padding. */
	xim_trace_hex(message ? event->xclient.data.b : NULL,
		message ? 20 : 0, payload);
	if (message && event->xclient.format == 32)
		for (int i = 0; i < 5; i++)
			data32[i] = (unsigned long)event->xclient.data.l[i] &
				0xffffffffUL;

	xim_trace_emit(name, ",\"type\":%d,\"window\":%lu,"
		"\"filter_window\":%lu,\"keycode\":%u,\"state\":%u,"
		"\"send_event\":%d,\"serial\":%lu,\"time\":%lu,\"result\":%d,"
		"\"argument_window\":%lu,\"propagate\":%d,\"event_mask\":%ld,"
		"\"focus_mode\":%d,\"focus_detail\":%d,\"cm_format\":%d,"
		"\"cm_message_type\":%lu,\"cm_raw_hex\":\"%s\","
		"\"cm_data32\":[%lu,%lu,%lu,%lu,%lu]",
		event != NULL ? event->type : -1,
		event != NULL ? event->xany.window : 0UL, window,
		key ? event->xkey.keycode : 0U,
		key ? event->xkey.state : 0U,
		event != NULL ? event->xany.send_event : 0,
		event != NULL ? event->xany.serial : 0UL,
		key ? event->xkey.time : 0UL, result, window, propagate, mask,
		focus ? event->xfocus.mode : -1,
		focus ? event->xfocus.detail : -1,
		message ? event->xclient.format : 0,
		message ? event->xclient.message_type : 0UL, payload,
		data32[0], data32[1], data32[2], data32[3], data32[4]);
}

Bool XFilterEvent(XEvent *event, Window window)
{
	static Bool (*next)(XEvent *, Window);
	Bool result;

	if (next == NULL)
		xim_trace_symbol("XFilterEvent", &next, sizeof(next));
	xim_trace_event("filter_enter", event, window, -1, False, 0);
	result = next(event, window);
	xim_trace_event("filter_exit", event, window, result, False, 0);
	return result;
}

Status XSendEvent(Display *display, Window window, Bool propagate, long mask,
	XEvent *event)
{
	static Status (*next)(Display *, Window, Bool, long, XEvent *);
	Status result;

	if (next == NULL)
		xim_trace_symbol("XSendEvent", &next, sizeof(next));
	xim_trace_event("send_enter", event, window, -1, propagate, mask);
	result = next(display, window, propagate, mask, event);
	xim_trace_event("send_exit", event, window, result, propagate, mask);
	return result;
}

int XIfEvent(Display *display, XEvent *event,
	Bool (*predicate)(Display *, XEvent *, XPointer), XPointer argument)
{
	static int (*next)(Display *, XEvent *,
		Bool (*)(Display *, XEvent *, XPointer), XPointer);
	int result;

	if (next == NULL)
		xim_trace_symbol("XIfEvent", &next, sizeof(next));
	/* event is an output parameter: never read its uninitialized entry
	 * storage, and pass the caller's predicate and argument unchanged. */
	xim_trace_event("if_event_enter", NULL, None, -1, False, 0);
	result = next(display, event, predicate, argument);
	xim_trace_event("if_event_exit", result == 0 ? event : NULL,
		None, result, False, 0);
	return result;
}

int Xutf8LookupString(XIC context, XKeyPressedEvent *event, char *buffer,
	int capacity, KeySym *key, Status *status)
{
	static int (*next)(XIC, XKeyPressedEvent *, char *, int, KeySym *, Status *);
	char hex[2 * XIM_TRACE_HEX + 1];
	int result, observed;
	size_t bytes = 0;
	XEvent copy;

	if (next == NULL)
		xim_trace_symbol("Xutf8LookupString", &next, sizeof(next));
	memset(&copy, 0, sizeof(copy));
	if (event != NULL)
		copy.xkey = *event;
	xim_trace_event("lookup_enter", event != NULL ? &copy : NULL,
		0, -1, False, 0);
	result = next(context, event, buffer, capacity, key, status);
	observed = status != NULL ? *status : -1;
	if ((observed == XLookupChars || observed == XLookupBoth) &&
	    result > 0 && result <= capacity && buffer != NULL)
		bytes = (size_t)result;
	xim_trace_hex(buffer, bytes, hex);
	xim_trace_emit("lookup_exit", ",\"bytes\":%d,\"status\":%d,"
		"\"hex\":\"%s\",\"hex_truncated\":%s,\"key\":%lu,"
		"\"keycode\":%u,\"state\":%u,\"send_event\":%d,"
		"\"serial\":%lu,\"time\":%lu",
		result, observed, hex, bytes > XIM_TRACE_HEX ? "true" : "false",
		key != NULL && (observed == XLookupKeySym ||
		observed == XLookupBoth) ? *key : 0UL,
		copy.xkey.keycode, copy.xkey.state, copy.xkey.send_event,
		copy.xkey.serial, copy.xkey.time);
	return result;
}

char *Xutf8ResetIC(XIC context)
{
	static char *(*next)(XIC);
	char hex[2 * XIM_TRACE_HEX + 1], *result;
	size_t bytes;

	if (next == NULL)
		xim_trace_symbol("Xutf8ResetIC", &next, sizeof(next));
	xim_trace_emit("reset_enter", ",\"context\":\"%p\"", (void *)context);
	result = next(context);
	bytes = result != NULL ? strnlen(result, XIM_TRACE_HEX) : 0;
	xim_trace_hex(result, bytes, hex);
	xim_trace_emit("reset_exit", ",\"null\":%s,\"hex\":\"%s\","
		"\"hex_truncated\":%s", result == NULL ? "true" : "false",
		hex, bytes == XIM_TRACE_HEX ? "true" : "false");
	return result;
}

void XSetICFocus(XIC context)
{
	static void (*next)(XIC);

	if (next == NULL)
		xim_trace_symbol("XSetICFocus", &next, sizeof(next));
	xim_trace_emit("focus_set_enter", ",\"context\":\"%p\"", (void *)context);
	next(context);
	xim_trace_emit("focus_set_exit", ",\"context\":\"%p\"", (void *)context);
}

void XUnsetICFocus(XIC context)
{
	static void (*next)(XIC);

	if (next == NULL)
		xim_trace_symbol("XUnsetICFocus", &next, sizeof(next));
	xim_trace_emit("focus_unset_enter", ",\"context\":\"%p\"", (void *)context);
	next(context);
	xim_trace_emit("focus_unset_exit", ",\"context\":\"%p\"", (void *)context);
}
