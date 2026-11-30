/* This program is free software; you can redistribute it and/or modify it
 * under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "libs/module_accessibility.h"
#include "libs/safemalloc.h"
#include <assert.h>
#include <dbus/dbus.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Link the production backend separately. Only the transport seam is replaced:
 * real private connections, bootstrap thread and libdbus message codecs stay
 * in use. Synthetic blocked output is deterministic, not a real socket test. */
#define A11Y "org.a11y.atspi."
#define CALLS 400U
#define INBOX_MAX 1024U
#define WIRE_LIMIT (64U * 1024U)
#define QUEUE_LIMIT (256U * 1024U)
static DBusMessage *inbox[INBOX_MAX];
static size_t head, tail, popped, sent, wire_bytes, signals, callbacks;
static bool blocked, replies[INBOX_MAX];
static dbus_uint32_t serial = 1;
static char expected_name[1025];
static bool check_name, check_events, check_text;
static char expected_text[FORM_ACCESSIBILITY_TEXT_MAX + 1];
static size_t names_checked;
static form_accessibility *adapter;
static unsigned int callback_mode;
static form_accessibility_node small[2];

void *fxmalloc(size_t bytes)
{
	void *memory = malloc(bytes);
	assert(bytes && memory);
	return memory;
}

void *fxcalloc(size_t count, size_t bytes)
{
	assert(count && bytes && count <= SIZE_MAX / bytes);
	void *memory = calloc(count, bytes);
	assert(memory);
	return memory;
}

static void push(DBusMessage *message)
{
	assert(message && tail < INBOX_MAX);
	inbox[tail++] = message;
}

DBusMessage *__wrap_dbus_connection_send_with_reply_and_block(
	DBusConnection *connection, DBusMessage *call, int timeout, DBusError *error)
{
	DBusMessage *reply;
	const char *member = dbus_message_get_member(call);
	dbus_bool_t enabled = TRUE;
	(void)connection;
	(void)timeout;
	(void)error;
	dbus_message_set_serial(call, 1);
	reply = dbus_message_new_method_return(call);
	assert(reply);
	if (!strcmp(member, "NameHasOwner"))
		assert(dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &enabled,
			DBUS_TYPE_INVALID));
	else if (!strcmp(member, "Get"))
	{
		DBusMessageIter iter, variant;
		dbus_message_iter_init_append(reply, &iter);
		assert(dbus_message_iter_open_container(&iter, DBUS_TYPE_VARIANT,
			"b", &variant));
		assert(dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN,
			&enabled));
		assert(dbus_message_iter_close_container(&iter, &variant));
	}
	else
	{
		const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
		assert(!strcmp(member, "GetAddress") && address);
		assert(dbus_message_append_args(reply, DBUS_TYPE_STRING, &address,
			DBUS_TYPE_INVALID));
	}
	return reply;
}

dbus_bool_t __wrap_dbus_connection_read_write(DBusConnection *connection,
	int timeout)
{
	(void)connection;
	assert(timeout == 0);
	return TRUE;
}

long __wrap_dbus_connection_get_outgoing_size(DBusConnection *connection)
{
	(void)connection;
	return blocked ? 1 : 0;
}

DBusDispatchStatus __wrap_dbus_connection_get_dispatch_status(
	DBusConnection *connection)
{
	(void)connection;
	return head < tail ? DBUS_DISPATCH_DATA_REMAINS : DBUS_DISPATCH_COMPLETE;
}

DBusMessage *__wrap_dbus_connection_pop_message(DBusConnection *connection)
{
	(void)connection;
	if (head == tail)
		return NULL;
	popped++;
	return inbox[head++];
}

dbus_bool_t __wrap_dbus_connection_send(DBusConnection *connection,
	DBusMessage *message, dbus_uint32_t *output_serial)
{
	char *wire = NULL;
	int bytes = 0;
	(void)connection;
	dbus_message_set_serial(message, serial++);
	if (output_serial)
		*output_serial = dbus_message_get_serial(message);
	assert(dbus_message_marshal(message, &wire, &bytes));
	assert(bytes > 0 && (unsigned)bytes <= WIRE_LIMIT);
	dbus_free(wire);
	sent++;
	wire_bytes += (unsigned)bytes;
	if (dbus_message_is_method_call(message, A11Y "Socket", "Embed"))
	{
		DBusMessage *reply = dbus_message_new_method_return(message);
		DBusMessageIter iter, structure;
		const char *bus = ":1.9999", *path = FORM_ACCESSIBILITY_ROOT;
		assert(reply);
		dbus_message_iter_init_append(reply, &iter);
		assert(dbus_message_iter_open_container(&iter, DBUS_TYPE_STRUCT,
			NULL, &structure));
		assert(dbus_message_iter_append_basic(&structure, DBUS_TYPE_STRING, &bus));
		assert(dbus_message_iter_append_basic(&structure, DBUS_TYPE_OBJECT_PATH,
			&path));
		assert(dbus_message_iter_close_container(&iter, &structure));
		push(reply);
	}
	else if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_SIGNAL)
	{
		if (check_events)
		{
			char expected_path[64];
			snprintf(expected_path, sizeof(expected_path),
				"/org/a11y/atspi/accessible/n%zu", signals + 2);
			assert(!strcmp(dbus_message_get_member(message), "PropertyChange"));
			assert(!strcmp(dbus_message_get_path(message), expected_path));
		}
		signals++;
	}
	else
	{
		dbus_uint32_t reply_to = dbus_message_get_reply_serial(message);
		assert(reply_to > 0 && reply_to < INBOX_MAX && !replies[reply_to]);
		replies[reply_to] = true;
		assert(dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_METHOD_RETURN);
		if (check_text)
		{
			const char *value;
			assert(dbus_message_get_args(message, NULL, DBUS_TYPE_STRING,
				&value, DBUS_TYPE_INVALID));
			assert(!strcmp(value, expected_text));
			names_checked++;
		}
		if (check_name)
		{
			DBusMessageIter iter, variant;
			const char *value;
			assert(dbus_message_has_signature(message, "v"));
			assert(dbus_message_iter_init(message, &iter));
			dbus_message_iter_recurse(&iter, &variant);
			assert(dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRING);
			dbus_message_iter_get_basic(&variant, &value);
			assert(!strcmp(value, expected_name));
			names_checked++;
		}
	}
	return TRUE;
}

static void reset_capture(void)
{
	assert(head == tail);
	head = tail = popped = sent = wire_bytes = signals = names_checked = 0;
	memset(replies, 0, sizeof(replies));
	blocked = check_name = check_events = check_text = false;
}

static void service(void)
{
	size_t before = sent;
	form_accessibility_service(adapter);
	assert(sent - before <= 32);
}

static void drain(void)
{
	for (unsigned int i = 0; i < 10000; i++)
	{
		service();
		assert(form_accessibility_state(adapter) == FORM_A11Y_READY);
		if (head == tail && form_accessibility_timeout(adapter) != 0)
			return;
	}
	assert(!"backend did not drain within bounded fixture turns");
}

static bool action(void *context, uint32_t id,
	enum form_accessibility_operation operation, int argument)
{
	(void)context;
	(void)argument;
	assert(id == 1 && operation == FORM_A11Y_ACTIVATE);
	callbacks++;
	if (callback_mode == 1)
	{
		small[1].name = "replacement";
		assert(form_accessibility_publish(adapter, small, 2));
	}
	else if (callback_mode == 2)
		assert(form_accessibility_publish(adapter, NULL, 0));
	return true;
}

static void open_adapter(const form_accessibility_node *nodes, size_t count)
{
	const struct timespec pause = {.tv_nsec = 1000000};
	reset_capture();
	adapter = form_accessibility_new(getenv("DBUS_SESSION_BUS_ADDRESS"),
		action, NULL);
	assert(adapter && form_accessibility_publish(adapter, nodes, count));
	for (unsigned int i = 0; i < 2000 &&
	    form_accessibility_state(adapter) != FORM_A11Y_READY; i++)
	{
		service();
		nanosleep(&pause, NULL);
	}
	assert(form_accessibility_state(adapter) == FORM_A11Y_READY);
	assert(signals == 0); /* No historical registration add burst. */
	reset_capture();
}

static void name_call(uint32_t id, dbus_uint32_t call_serial)
{
	char path[64];
	const char *interface = A11Y "Accessible", *property = "Name";
	snprintf(path, sizeof(path), "/org/a11y/atspi/accessible/n%u", id);
	DBusMessage *call = dbus_message_new_method_call(":1.9999", path,
		DBUS_INTERFACE_PROPERTIES, "Get");
	assert(call && dbus_message_append_args(call, DBUS_TYPE_STRING, &interface,
		DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID));
	dbus_message_set_serial(call, call_serial);
	push(call);
}

static void action_call(dbus_uint32_t call_serial)
{
	int index = 0;
	DBusMessage *call = dbus_message_new_method_call(":1.9999",
		"/org/a11y/atspi/accessible/n1", A11Y "Action", "DoAction");
	assert(call && dbus_message_append_args(call, DBUS_TYPE_INT32, &index,
		DBUS_TYPE_INVALID));
	dbus_message_set_serial(call, call_serial);
	push(call);
}

static void blocked_output(void)
{
	memset(expected_name, 'q', sizeof(expected_name) - 1);
	small[1].name = expected_name;
	open_adapter(small, 2);
	for (unsigned int i = 1; i <= CALLS; i++)
		name_call(1, i);
	action_call(CALLS + 1);
	action_call(CALLS + 2);
	blocked = check_name = true;
	for (unsigned int i = 0; i < 50; i++)
		service();
	assert(form_accessibility_state(adapter) == FORM_A11Y_READY);
	assert(popped > 1 && popped < CALLS && sent + 1 == popped);
	assert(wire_bytes <= QUEUE_LIMIT && callbacks == 0);
	assert(names_checked == sent && head < tail);
	assert(form_accessibility_timeout(adapter) == -1);
	assert(form_accessibility_events(adapter) & POLLOUT);
	size_t stopped = popped, accepted = sent;
	for (unsigned int i = 0; i < 10; i++)
		service();
	assert(popped == stopped && sent == accepted && callbacks == 0);
	/* Release output and confirm exact once replies/callbacks after the pending
	 * serialized message, with no action execution while it was blocked. */
	blocked = false;
	check_name = false;
	drain();
	assert(callbacks == 2 && popped == CALLS + 2 && sent == CALLS + 2);
	for (unsigned int i = 1; i <= CALLS + 2; i++)
		assert(replies[i]);
	form_accessibility_destroy(adapter);
	puts("PASS blocked256KiB charge, one pending,32-per-turn, "
		"exact once replies/actions");
}

static void blocked_events(void)
{
	form_accessibility_node *nodes = fxcalloc(CALLS + 2, sizeof(*nodes));
	char first[1025], second[1025];
	memset(first, 'a', 1024);
	memset(second, 'b', 1024);
	first[1024] = second[1024] = '\0';
	nodes[0] = small[0];
	nodes[1] = (form_accessibility_node){.id = 1, .role = FORM_A11Y_LIST,
		.name = "list"};
	/* First release a stalled event sequence; then destroy a second adapter
	 * with a serialized event pending and its from/to snapshots retained. */
	for (unsigned int teardown = 0; teardown < 2; teardown++)
	{
		for (unsigned int i = 2; i < CALLS + 2; i++)
			nodes[i] = (form_accessibility_node){.id = i, .parent = 1,
				.role = FORM_A11Y_LIST_ITEM, .name = first};
		open_adapter(nodes, CALLS + 2);
		for (unsigned int i = 2; i < CALLS + 2; i++)
			nodes[i].name = second;
		assert(form_accessibility_publish(adapter, nodes, CALLS + 2));
		blocked = check_events = true;
		for (unsigned int i = 0; i < 100; i++)
			service();
		assert(form_accessibility_state(adapter) == FORM_A11Y_READY);
		assert(signals > 1 && signals < CALLS && wire_bytes <= QUEUE_LIMIT);
		assert(form_accessibility_timeout(adapter) == -1 && popped == 0);
		size_t stopped = signals;
		for (unsigned int i = 0; i < 10; i++)
			service();
		assert(signals == stopped);
		if (!teardown)
		{
			blocked = false;
			drain();
			assert(signals == CALLS);
		}
		form_accessibility_destroy(adapter);
	}
	free(nodes);
	puts("PASS blocked event continuation without duplicates/reordering, "
		"pending-event teardown");
}

static void publication_lifetime(void)
{
	small[1].name = "initial";
	open_adapter(small, 2);
	callback_mode = 1;
	action_call(1);
	drain();
	assert(replies[1] && signals == 1 && callbacks == 3);
	/* An identical publication is harmless even with all three slots occupied. */
	small[1].name = "second";
	assert(form_accessibility_publish(adapter, small, 2));
	small[1].name = "third";
	assert(form_accessibility_publish(adapter, small, 2));
	assert(form_accessibility_publish(adapter, small, 2));
	assert(form_accessibility_state(adapter) == FORM_A11Y_READY);
	small[1].name = "fourth";
	assert(!form_accessibility_publish(adapter, small, 2));
	assert(form_accessibility_state(adapter) == FORM_A11Y_UNAVAILABLE);
	assert(form_accessibility_fd(adapter) == -1);
	form_accessibility_destroy(adapter);
	/* Destroy with all three retained from/to/current snapshot slots. */
	open_adapter(small, 2);
	small[1].name = "retained-from";
	assert(form_accessibility_publish(adapter, small, 2));
	small[1].name = "retained-current";
	assert(form_accessibility_publish(adapter, small, 2));
	form_accessibility_destroy(adapter);
	open_adapter(small, 2);
	callback_mode = 2;
	action_call(1);
	service();
	assert(callbacks == 4 && form_accessibility_state(adapter) != FORM_A11Y_READY);
	assert(form_accessibility_fd(adapter) == -1);
	form_accessibility_destroy(adapter);
	callback_mode = 0;
	puts("PASS callback replacement/empty revoke, "
		"explicit fourth-distinct refusal, retained teardown");
}

static void text_copy_and_limits(void)
{
	form_accessibility_node nodes[2] = {small[0], small[1]};
	char *text = fxmalloc(FORM_ACCESSIBILITY_TEXT_MAX + 2);
	memset(text, 't', FORM_ACCESSIBILITY_TEXT_MAX + 1);
	text[FORM_ACCESSIBILITY_TEXT_MAX] = '\0';
	nodes[1].text = text;
	strcpy(expected_text, text);
	open_adapter(nodes, 2);
	memset(text, 'x', FORM_ACCESSIBILITY_TEXT_MAX);
	free(text);
	DBusMessage *call = dbus_message_new_method_call(":1.9999",
		"/org/a11y/atspi/accessible/n1", A11Y "Text", "GetText");
	int first = 0, last = -1;
	assert(call && dbus_message_append_args(call, DBUS_TYPE_INT32, &first,
		DBUS_TYPE_INT32, &last, DBUS_TYPE_INVALID));
	dbus_message_set_serial(call, 1);
	push(call);
	check_text = true;
	drain();
	assert(names_checked == 1);
	form_accessibility_destroy(adapter);
	text = fxmalloc(FORM_ACCESSIBILITY_TEXT_MAX + 2);
	memset(text, 't', FORM_ACCESSIBILITY_TEXT_MAX + 1);
	text[FORM_ACCESSIBILITY_TEXT_MAX + 1] = '\0';
	for (unsigned int field = 0; field < 2; field++)
	{
		nodes[1] = small[1];
		if (field == 0)
		{
			text[FORM_ACCESSIBILITY_NAME_MAX + 1] = '\0';
			nodes[1].name = text;
		}
		else
		{
			text[FORM_ACCESSIBILITY_NAME_MAX + 1] = 't';
			nodes[1].text = text;
		}
		open_adapter(small, 2);
		assert(!form_accessibility_publish(adapter, nodes, 2));
		assert(form_accessibility_state(adapter) == FORM_A11Y_UNAVAILABLE);
		assert(form_accessibility_fd(adapter) == -1);
		form_accessibility_destroy(adapter);
	}
	free(text);
	puts("PASS owned4096-byte text, per-name1025/per-text4097 refusal");
}

static void snapshot_limits(void)
{
	const size_t count = 2048;
	form_accessibility_node *nodes = fxcalloc(FORM_ACCESSIBILITY_MAX + 1,
		sizeof(*nodes));
	char *full = fxmalloc(1025), *last = fxmalloc(1025);
	memset(full, 'a', 1024);
	full[1024] = '\0';
	memset(last, 'b', 1024);
	last[1022] = '\0';
	nodes[0] = (form_accessibility_node){.role = FORM_A11Y_APPLICATION,
		.name = "r"};
	nodes[1] = (form_accessibility_node){.id = 1, .role = FORM_A11Y_LIST,
		.name = "l"};
	for (size_t i = 2; i < count; i++)
		nodes[i] = (form_accessibility_node){.id = (uint32_t)i, .parent = 1,
			.role = FORM_A11Y_LIST_ITEM, .name = full};
	nodes[count - 1].name = last;
	open_adapter(nodes, count); /* Exactly2MiB arena, including NULs. */
	strcpy(expected_name, last);
	memset(full, 'x', 1024);
	memset(last, 'x', 1022);
	free(full);
	free(last);
	name_call((uint32_t)count - 1, 1);
	check_name = true;
	drain();
	assert(names_checked == 1); /* Query must use owned immutable copy. */
	form_accessibility_destroy(adapter);
	/* Restore caller storage for the over-limit publication on a fresh bridge. */
	full = fxmalloc(1025);
	last = fxmalloc(1025);
	memset(full, 'a', 1024);
	full[1024] = '\0';
	memset(last, 'b', 1023);
	last[1023] = '\0';
	for (size_t i = 2; i < count; i++)
		nodes[i].name = full;
	nodes[count - 1].name = last;
	open_adapter(small, 2);
	assert(!form_accessibility_publish(adapter, nodes, count)); /*2MiB+1. */
	assert(form_accessibility_state(adapter) == FORM_A11Y_UNAVAILABLE);
	form_accessibility_destroy(adapter);
	free(full);
	free(last);
	/* Full4352 accepted; independently exceed each row/control/total bound. */
	for (unsigned int variant = 0; variant < 4; variant++)
	{
		nodes[0] = (form_accessibility_node){.role = FORM_A11Y_APPLICATION,
			.name = "root"};
		for (size_t i = 1; i <= FORM_ACCESSIBILITY_MAX; i++)
			nodes[i] = (form_accessibility_node){.id = (uint32_t)i,
				.role = i <= FORM_ACCESSIBILITY_ROWS_MAX ?
				FORM_A11Y_LIST_ITEM : FORM_A11Y_LABEL, .name = "node"};
		open_adapter(small, 2);
		if (variant == 0)
			assert(form_accessibility_publish(adapter, nodes, FORM_ACCESSIBILITY_MAX));
		else
		{
			if (variant == 1)
				nodes[1].role = FORM_A11Y_LABEL;
			if (variant == 2)
				nodes[FORM_ACCESSIBILITY_ROWS_MAX + 1].role = FORM_A11Y_LIST_ITEM;
			assert(!form_accessibility_publish(adapter, nodes,
				FORM_ACCESSIBILITY_MAX + (variant == 3)));
			assert(form_accessibility_state(adapter) == FORM_A11Y_UNAVAILABLE);
		}
		form_accessibility_destroy(adapter);
	}
	free(nodes);
	puts("PASS actual copied2MiB arena, byte+1 refusal,4352 nodes, "
		"independent row/control/total limits");
}

int main(void)
{
	assert(getenv("DBUS_SESSION_BUS_ADDRESS"));
	small[0] = (form_accessibility_node){.role = FORM_A11Y_APPLICATION,
		.name = "root"};
	small[1] = (form_accessibility_node){.id = 1, .role = FORM_A11Y_BUTTON,
		.name = "button", .activate = true,
		.states = FORM_A11Y_STATE(8) | FORM_A11Y_STATE(24)};
	blocked_output();
	blocked_events();
	publication_lifetime();
	text_copy_and_limits();
	snapshot_limits();
	dbus_shutdown();
	return 0;
}
