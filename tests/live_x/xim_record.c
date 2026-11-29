/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or any later version.
 * Separate XRecord diagnostic; never linked into an installed module.
 */

#include "config.h"
#include <X11/Xlib.h>
#include <X11/extensions/record.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define XIM_RECORD_BLOCK 4096U
#define XIM_RECORD_LIMIT (16U * 1024U * 1024U)

typedef struct
{
	int output;
	size_t written;
	unsigned long sequence;
	bool failed;
	bool ended;
	bool ready;
	int major, minor;
} xim_record_state;

static volatile sig_atomic_t xim_record_stop;

static void xim_record_signal(int signal_number)
{
	(void)signal_number;
	xim_record_stop = 1;
}

static uint64_t xim_record_time(void)
{
	struct timespec now;

	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
		return 0;
	return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
		(uint64_t)now.tv_nsec;
}

static void xim_record_truncated(xim_record_state *state, const char *reason)
{
	char line[256];
	int bytes;

	if (state->failed)
		return;
	bytes = snprintf(line, sizeof(line),
		"{\"event\":\"truncated\",\"reason\":\"%s\","
		"\"monotonic_ns\":%" PRIu64 ",\"byte_limit\":%u,"
		"\"block_limit\":%u}\n", reason, xim_record_time(),
		XIM_RECORD_LIMIT, XIM_RECORD_BLOCK);
	if (bytes > 0 && (size_t)bytes <= XIM_RECORD_LIMIT - state->written)
		(void)write(state->output, line, (size_t)bytes);
	state->failed = true;
	xim_record_stop = 1;
}

static void xim_record_line(xim_record_state *state, const char *line,
	int bytes)
{
	if (state->failed)
		return;
	/* Keep room for an explicit truncation marker; never truncate evidence
	 * by overwriting a file or silently dropping an oversized block. */
	if (bytes < 0 || (size_t)bytes + 256 >
	    XIM_RECORD_LIMIT - state->written)
	{
		xim_record_truncated(state, "total_byte_limit");
		return;
	}
	if (write(state->output, line, (size_t)bytes) != bytes)
	{
		fprintf(stderr, "xim_record: output write failed\n");
		state->failed = true;
		xim_record_stop = 1;
		return;
	}
	state->written += (size_t)bytes;
}

static void xim_record_callback(XPointer closure, XRecordInterceptData *data)
{
	xim_record_state *state = (void *)closure;
	char hex[2 * XIM_RECORD_BLOCK + 1], line[2 * XIM_RECORD_BLOCK + 512];
	static const char digits[] = "0123456789abcdef";
	const char *direction;
	size_t bytes;
	int count;

	if (data == NULL)
		return;
	if (data->category == XRecordEndOfData)
		state->ended = true;
	if (state->failed)
		goto done;
	if (data->category == XRecordStartOfData)
	{
		count = snprintf(line, sizeof(line),
			"{\"event\":\"ready\",\"monotonic_ns\":%" PRIu64 ","
			"\"version\":[%d,%d],\"clients\":\"all\","
			"\"core_requests\":[18,25],\"core_replies\":[20,20],"
			"\"delivered_events\":[2,35]}\n",
			xim_record_time(), state->major, state->minor);
		xim_record_line(state, line, count);
		state->ready = !state->failed;
		goto done;
	}
	if (data->data_len > XIM_RECORD_BLOCK / 4)
	{
		xim_record_truncated(state, "intercept_block_limit");
		goto done;
	}
	bytes = (size_t)data->data_len * 4;
	if (bytes != 0 && data->data == NULL)
	{
		xim_record_truncated(state, "missing_intercept_storage");
		goto done;
	}
	for (size_t i = 0; i < bytes; i++)
	{
		hex[2 * i] = digits[data->data[i] >> 4];
		hex[2 * i + 1] = digits[data->data[i] & 15];
	}
	hex[2 * bytes] = '\0';
	direction = data->category == XRecordFromServer ? "from_server" :
		data->category == XRecordFromClient ? "from_client" : "control";
	count = snprintf(line, sizeof(line),
		"{\"seq\":%lu,\"event\":\"record\",\"direction\":\"%s\","
		"\"category\":%d,\"id_base\":%lu,\"client_swapped\":%s,"
		"\"server_time\":%lu,\"client_seq\":%lu,"
		"\"monotonic_ns\":%" PRIu64 ",\"bytes\":%zu,\"rawhex\":\"%s\"}\n",
		++state->sequence, direction, data->category, data->id_base,
		data->client_swapped ? "true" : "false", data->server_time,
		data->client_seq, xim_record_time(), bytes, hex);
	if (count < 0 || (size_t)count >= sizeof(line))
		xim_record_truncated(state, "record_format_limit");
	else
		xim_record_line(state, line, count);
done:
	/* XRecord owns every callback datum, including zero-length controls. */
	XRecordFreeData(data);
}

int main(int argc, char **argv)
{
	const char *display_name = NULL, *output = NULL;
	Display *control = NULL, *data_display = NULL;
	XRecordRange *range = NULL;
	XRecordClientSpec clients = XRecordAllClients;
	XRecordContext context = 0;
	xim_record_state state = {.output = -1};
	struct sigaction action;
	struct stat st;
	bool enabled = false;
	int result = 1;

	for (int i = 1; i < argc; i++)
	{
		if (i + 1 < argc && strcmp(argv[i], "--display") == 0)
			display_name = argv[++i];
		else if (i + 1 < argc && strcmp(argv[i], "--output") == 0)
			output = argv[++i];
		else
			goto usage;
	}
	if (display_name == NULL || output == NULL)
		goto usage;
	state.output = open(output, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC |
		O_NOFOLLOW | O_NONBLOCK, 0600);
	if (state.output < 0 || fstat(state.output, &st) != 0 ||
	    !S_ISREG(st.st_mode))
	{
		fprintf(stderr, "xim_record: output must be a new regular file\n");
		goto done;
	}
	memset(&action, 0, sizeof(action));
	action.sa_handler = xim_record_signal;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGTERM, &action, NULL) != 0 ||
	    sigaction(SIGINT, &action, NULL) != 0)
		goto done;
	control = XOpenDisplay(display_name);
	data_display = XOpenDisplay(display_name);
	if (control == NULL || data_display == NULL ||
	    !XRecordQueryVersion(control, &state.major, &state.minor))
	{
		fprintf(stderr, "xim_record: RECORD display unavailable\n");
		goto done;
	}
	range = XRecordAllocRange();
	if (range == NULL)
		goto done;
	memset(range, 0, sizeof(*range));
	range->core_requests.first = 18;
	range->core_requests.last = 25;
	range->core_replies.first = range->core_replies.last = 20;
	range->delivered_events.first = 2;
	range->delivered_events.last = 35;
	context = XRecordCreateContext(control,
		XRecordFromServerTime | XRecordFromClientTime |
		XRecordFromClientSequence, &clients, 1, &range, 1);
	if (context == 0)
		goto done;
	/* Publish context creation before enabling on the independent connection. */
	XSync(control, False);
	if (!XRecordEnableContextAsync(data_display, context,
	    xim_record_callback, (XPointer)&state))
		goto done;
	enabled = true;
	while (!xim_record_stop && !state.ended)
	{
		struct pollfd fd = {ConnectionNumber(data_display), POLLIN, 0};
		int ready = poll(&fd, 1, 100);

		if (ready < 0 && errno == EINTR)
			continue;
		if (ready < 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL)))
		{
			state.failed = true;
			break;
		}
		/* Async replies can already be buffered by EnableContextAsync. */
		XRecordProcessReplies(data_display);
	}
	result = state.ready && !state.failed && xim_record_stop ? 0 : 1;
done:
	/* Signal handlers only set a flag. Disable/free through the control
	 * connection here, never recursively inside a RECORD callback. */
	if (enabled)
	{
		uint64_t started = xim_record_time();
		char line[256];
		int count;

		XRecordDisableContext(control, context);
		XFlush(control);
		/* EndOfData fences the recorded tail. A successful control request
		 * alone cannot prove that all data-connection callbacks were read.
		 * Polling is bounded; Xlib calls themselves are not preemptible. */
		while (!state.ended && started != 0 &&
		    xim_record_time() - started < UINT64_C(1000000000))
		{
			struct pollfd fd = {
				ConnectionNumber(data_display), POLLIN, 0};
			int ready = poll(&fd, 1, 50);

			if (ready < 0 && errno == EINTR)
				continue;
			if (ready < 0 ||
			    (fd.revents & (POLLERR | POLLHUP | POLLNVAL)))
				break;
			XRecordProcessReplies(data_display);
		}
		if (state.ended && !state.failed)
		{
			count = snprintf(line, sizeof(line),
				"{\"event\":\"complete\",\"end_of_data\":true,"
				"\"monotonic_ns\":%" PRIu64 "}\n", xim_record_time());
			xim_record_line(&state, line, count);
		}
		else
		{
			count = snprintf(line, sizeof(line),
				"{\"event\":\"incomplete\",\"end_of_data\":%s,"
				"\"monotonic_ns\":%" PRIu64 "}\n",
				state.ended ? "true" : "false", xim_record_time());
			if (count > 0 && (size_t)count <=
			    XIM_RECORD_LIMIT - state.written)
				(void)write(state.output, line, (size_t)count);
			state.failed = true;
		}
	}
	if (state.failed)
		result = 1;
	if (context != 0)
		XRecordFreeContext(control, context);
	if (range != NULL)
		XFree(range);
	if (data_display != NULL)
		XCloseDisplay(data_display);
	if (control != NULL)
		XCloseDisplay(control);
	if (state.output >= 0)
		close(state.output);
	return result;
usage:
	fprintf(stderr, "usage: xim_record --display DISPLAY --output FILE\n");
	return 2;
}
