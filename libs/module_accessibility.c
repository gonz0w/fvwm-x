/* This program is free software; you can redistribute it and/or modify it
 * under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "module_accessibility.h"
#include "libs/font_text.h"
#include "libs/safemalloc.h"
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool form_accessibility_row_prepare(form_accessibility_row_set *rows,
	uint64_t *next_id, uint32_t parent, int generation, int count)
{
	if (rows == NULL || next_id == NULL || parent == 0 || generation < 0 ||
	    count < 0 || (unsigned)count > FORM_ACCESSIBILITY_ROWS_MAX || *next_id == 0 ||
	    *next_id > (uint64_t)UINT32_MAX + 1)
		return false;
	if (rows->parent == parent && rows->generation == generation &&
	    rows->count == count)
		return true;
	if ((uint64_t)count > (uint64_t)UINT32_MAX + 1 - *next_id)
		return false;
	*rows = (form_accessibility_row_set){.parent = parent,
		.first_id = count != 0 ? (uint32_t)*next_id : 0,
		.generation = generation, .count = count};
	*next_id += (unsigned)count;
	return true;
}

bool form_accessibility_row_resolve(const form_accessibility_row_set *rows,
	uint32_t id, int generation, int count, int *index)
{
	if (index != NULL)
		*index = -1;
	if (rows == NULL || index == NULL || rows->parent == 0 ||
	    rows->generation != generation || rows->count != count || count <= 0 ||
	    (unsigned)count > FORM_ACCESSIBILITY_ROWS_MAX || rows->first_id == 0 ||
	    id < rows->first_id || (uint64_t)id - rows->first_id >= (unsigned)count)
		return false;
	*index = (int)(id - rows->first_id);
	return true;
}

bool form_accessibility_text(const char *text, size_t limit, int *characters)
{
	size_t length, offset = 0;
	int count = 0;

	if (characters)
		*characters = 0;
	if (!text || limit > FORM_ACCESSIBILITY_TEXT_MAX)
		return false;
	length = strnlen(text, limit + 1);
	if (length > limit)
		return false;
	while (offset < length)
	{
		uint32_t scalar;
		size_t bytes = font_text_utf8((const unsigned char *)text + offset,
			length - offset, &scalar);
		if ((bytes == 1 && scalar == 0xfffd) ||
		    (scalar < 0x20 && scalar != '\n' && scalar != '\t') ||
		    (scalar >= 0x7f && scalar <= 0x9f))
			return false;
		offset += bytes;
		count++;
	}
	if (characters)
		*characters = count;
	return true;
}

bool form_accessibility_range(const char *text, int start, int end,
	size_t *first_byte, size_t *bytes)
{
	int count;
	size_t first = 0, last = 0, length;

	if (first_byte)
		*first_byte = 0;
	if (bytes)
		*bytes = 0;
	if (!first_byte || !bytes || !form_accessibility_text(text,
	    FORM_ACCESSIBILITY_TEXT_MAX, &count) || start < 0 || start > count ||
	    end < -1 || (end != -1 && (end < start || end > count)))
		return false;
	if (end == -1)
		end = count;
	length = strlen(text);
	for (int i = 0; i < end; i++)
	{
		uint32_t scalar;
		last += font_text_utf8((const unsigned char *)text + last,
			length - last, &scalar);
		if (i < start)
			first = last;
	}
	*first_byte = first;
	*bytes = last - first;
	return true;
}

bool form_accessibility_path(const char *path, uint32_t *id)
{
	const char prefix[] = "/org/a11y/atspi/accessible/n";
	uint32_t value = 0;

	if (id)
		*id = 0;
	if (!path || !id)
		return false;
	if (!strcmp(path, FORM_ACCESSIBILITY_ROOT))
		return true;
	if (strncmp(path, prefix, sizeof(prefix) - 1))
		return false;
	path += sizeof(prefix) - 1;
	if (*path < '1' || *path > '9')
		return false;
	for (unsigned int n = 0; *path; n++, path++)
	{
		if (n >= 10 || *path < '0' || *path > '9' ||
		    value > (UINT32_MAX - (unsigned)(*path - '0')) / 10)
			return false;
		value = value * 10 + (unsigned)(*path - '0');
	}
	*id = value;
	return true;
}

typedef struct
{
	uint32_t id, position;
} node_index;

static int node_index_compare(const void *left, const void *right)
{
	const node_index *a = left, *b = right;

	return a->id < b->id ? -1 : a->id != b->id;
}

static size_t node_index_find(const node_index *index, size_t count, uint32_t id)
{
	size_t first = 0, last = count;

	while (first < last)
	{
		size_t middle = first + (last - first) / 2;

		if (index[middle].id < id)
			first = middle + 1;
		else
			last = middle;
	}
	return first < count && index[first].id == id ? index[first].position :
		SIZE_MAX;
}

/* Index and aggregate lengths are operation-local. Parents precede children in
 * source order, while IDs need not be sorted or contiguous. */
static bool nodes_prepare(const form_accessibility_node *nodes, size_t count,
	node_index *index, size_t *string_bytes)
{
	size_t rows = 0, controls = 0;

	*string_bytes = 0;
	if (count > FORM_ACCESSIBILITY_MAX || (count && (!nodes || !index)))
		return false;
	for (size_t i = 0; i < count; i++)
	{
		int characters;
		size_t bytes;

		if ((i == 0 && (nodes[i].id || nodes[i].parent ||
		    nodes[i].role != FORM_A11Y_APPLICATION)) ||
		    (i && !nodes[i].id) || nodes[i].width < 0 ||
		    nodes[i].height < 0 || !form_accessibility_text(nodes[i].name,
		    FORM_ACCESSIBILITY_NAME_MAX, NULL) ||
		    ((nodes[i].activate || nodes[i].focus || nodes[i].selection) &&
		     !nodes[i].name[0]))
			return false;
		if (nodes[i].text && (!form_accessibility_text(nodes[i].text,
		    FORM_ACCESSIBILITY_TEXT_MAX, &characters) || nodes[i].caret < 0 ||
		    nodes[i].caret > characters))
			return false;
		if ((!nodes[i].text && nodes[i].set_caret) ||
		    (nodes[i].selection && nodes[i].role != FORM_A11Y_LIST))
			return false;
		if (nodes[i].role == FORM_A11Y_LIST_ITEM)
			rows++;
		else
			controls++;
		if (rows > FORM_ACCESSIBILITY_ROWS_MAX ||
		    controls > FORM_ACCESSIBILITY_CONTROLS_MAX)
			return false;
		bytes = strlen(nodes[i].name) + 1;
		if (nodes[i].text)
			bytes += strlen(nodes[i].text) + 1;
		if (bytes > FORM_ACCESSIBILITY_STRINGS_MAX - *string_bytes)
			return false;
		*string_bytes += bytes;
		index[i] = (node_index){nodes[i].id, (uint32_t)i};
	}
	qsort(index, count, sizeof(*index), node_index_compare);
	for (size_t i = 0; i < count; i++)
	{
		if (i && index[i - 1].id == index[i].id)
			return false;
		if (i && node_index_find(index, count,
		    nodes[i].parent) >= i)
			return false;
	}
	return true;
}

bool form_accessibility_nodes(const form_accessibility_node *nodes,
	size_t count)
{
	node_index *index;
	size_t bytes;
	bool valid;

	if (count == 0)
		return true;
	if (count > FORM_ACCESSIBILITY_MAX || nodes == NULL)
		return false;
	index = calloc(count, sizeof(*index));
	if (index == NULL)
		return false;
	valid = nodes_prepare(nodes, count, index, &bytes);
	free(index);
	return valid;
}

#ifdef FORM_ACCESSIBILITY_DBUS
#include <dbus/dbus.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

#define A11Y "org.a11y.atspi."
#define NULL_PATH "/org/a11y/atspi/null"
#define WIRE_MAX (64 * 1024)
#define QUEUE_MAX (256 * 1024)
#define TURN_MAX 32U

typedef struct
{
	atomic_uint references;
	atomic_bool finished;
	char address[2049];
	DBusConnection *connection;
	enum form_accessibility_status result;
} bootstrap;

typedef struct
{
	form_accessibility_node node;
	uint32_t sibling, child_first, children;
} owned_node;

typedef struct
{
	owned_node *nodes;
	node_index *index;
	uint32_t *children;
	char *strings;
	size_t count;
} owned_snapshot;

enum event_phase
{
	EVENT_REMOVE, EVENT_CHANGE, EVENT_ADD, EVENT_SELECTION, EVENT_DONE
};

typedef struct
{
	enum event_phase phase;
	size_t position;
	unsigned int step;
} event_cursor;

struct form_accessibility
{
	bootstrap *job;
	DBusConnection *connection;
	form_accessibility_action action;
	void *context;
	/* current owns all method/action lookup data. from/to retain an immutable
	 * notification transition; current may additionally be one waiting tree. */
	owned_snapshot *current, *from, *to;
	owned_node *nodes;
	size_t count;
	event_cursor cursor;
	/* Native-order positions for only the nodes with pending notifications. */
	uint32_t *changes;
	size_t change_first[EVENT_DONE], change_count[EVENT_DONE];
	DBusMessage *pending_message;
	size_t pending_bytes, queued_charge;
	bool pending_embed;
	unsigned int turn_sent;
	enum form_accessibility_status status;
	dbus_uint32_t embed_serial;
	int application_id;
	double embed_deadline;
	char parent_bus[256], parent_path[256];
	bool buffered;
};

static void snapshot_free(owned_snapshot *snapshot)
{
	if (snapshot != NULL)
	{
		free(snapshot->nodes);
		free(snapshot->index);
		free(snapshot->children);
		free(snapshot->strings);
		free(snapshot);
	}
}

static void snapshots_clear(form_accessibility *a)
{
	if (a->current != a->from && a->current != a->to)
		snapshot_free(a->current);
	if (a->from != a->to)
		snapshot_free(a->from);
	snapshot_free(a->to);
	a->current = a->from = a->to = NULL;
	a->nodes = NULL;
	a->count = 0;
	free(a->changes);
	a->changes = NULL;
	a->cursor = (event_cursor){.phase = EVENT_DONE};
}

static owned_snapshot *snapshot_new(const form_accessibility_node *nodes,
	size_t count)
{
	owned_snapshot *snapshot;
	size_t bytes, used = 0, child_first = 0;

	snapshot = fxcalloc(1, sizeof(*snapshot));
	snapshot->index = fxcalloc(count, sizeof(*snapshot->index));
	if (!nodes_prepare(nodes, count, snapshot->index, &bytes))
	{
		snapshot_free(snapshot);
		return NULL;
	}
	snapshot->count = count;
	snapshot->nodes = fxcalloc(count, sizeof(*snapshot->nodes));
	snapshot->children = fxcalloc(count, sizeof(*snapshot->children));
	snapshot->strings = fxmalloc(bytes);
	for (size_t i = 0; i < count; i++)
	{
		owned_node *owned = &snapshot->nodes[i];
		size_t length = strlen(nodes[i].name) + 1;

		owned->node = nodes[i];
		memcpy(snapshot->strings + used, nodes[i].name, length);
		owned->node.name = snapshot->strings + used;
		used += length;
		if (nodes[i].text)
		{
			length = strlen(nodes[i].text) + 1;
			memcpy(snapshot->strings + used, nodes[i].text, length);
			owned->node.text = snapshot->strings + used;
			used += length;
		}
		if (i)
		{
			size_t parent = node_index_find(snapshot->index, count,
				nodes[i].parent);

			owned->sibling = snapshot->nodes[parent].children++;
		}
	}
	for (size_t i = 0; i < count; i++)
	{
		snapshot->nodes[i].child_first = (uint32_t)child_first;
		child_first += snapshot->nodes[i].children;
	}
	for (size_t i = 1; i < count; i++)
	{
		size_t parent = node_index_find(snapshot->index, count,
			nodes[i].parent);

		snapshot->children[snapshot->nodes[parent].child_first +
			snapshot->nodes[i].sibling] = (uint32_t)i;
	}
	return snapshot;
}

static owned_node *snapshot_find(const owned_snapshot *snapshot, uint32_t id)
{
	size_t position;

	if (snapshot == NULL)
		return NULL;
	position = node_index_find(snapshot->index, snapshot->count, id);
	return position == SIZE_MAX ? NULL : &snapshot->nodes[position];
}

static pthread_once_t threads_once = PTHREAD_ONCE_INIT;
static bool threads_ready;

static void initialize_threads(void)
{
	threads_ready = dbus_threads_init_default();
}

static double monotonic_time(void)
{
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now))
		return 0;
	return now.tv_sec + now.tv_nsec / 1000000000.0;
}

static void close_connection(DBusConnection *connection)
{
	if (connection)
	{
		dbus_connection_close(connection);
		dbus_connection_unref(connection);
	}
}

static void bootstrap_release(bootstrap *job)
{
	if (atomic_fetch_sub_explicit(&job->references, 1,
	    memory_order_acq_rel) == 1)
	{
		close_connection(job->connection);
		free(job);
	}
}

/* Same local-only admission policy as the native Tray/Notify adapters; no
 * autolaunch, multiple addresses, TCP or executable transports. */
static bool address_valid(const char *address)
{
	DBusAddressEntry **entries = NULL;
	DBusError error;
	const char *field, *comma, *path, *abstract;
	int count = 0;
	bool valid = false;

	if (!address || strnlen(address, 2049) > 2048 ||
	    strncmp(address, "unix:", 5) || strchr(address, ';'))
		return false;
	field = address + 5;
	if (strncmp(field, "path=", 5) && strncmp(field, "abstract=", 9))
		return false;
	comma = strchr(field, ',');
	if (comma && (strncmp(comma, ",guid=", 6) || strchr(comma + 1, ',')))
		return false;
	dbus_error_init(&error);
	if (dbus_parse_address(address, &entries, &count, &error) && count == 1)
	{
		path = dbus_address_entry_get_value(entries[0], "path");
		abstract = dbus_address_entry_get_value(entries[0], "abstract");
		valid = (path && !abstract && path[0] == '/' &&
			form_accessibility_text(path, 1024, NULL)) ||
		    (abstract && !path && abstract[0] &&
			form_accessibility_text(abstract, 1024, NULL));
	}
	if (entries)
		dbus_address_entries_free(entries);
	dbus_error_free(&error);
	return valid;
}

static DBusConnection *open_bus(const char *address)
{
	DBusError error;
	DBusConnection *connection;

	if (!address_valid(address))
		return NULL;
	dbus_error_init(&error);
	connection = dbus_connection_open_private(address, &error);
	if (connection)
	{
		dbus_connection_set_exit_on_disconnect(connection, FALSE);
		dbus_connection_set_max_message_size(connection, WIRE_MAX);
		dbus_connection_set_max_received_size(connection, QUEUE_MAX);
		dbus_connection_set_max_message_unix_fds(connection, 0);
		dbus_connection_set_max_received_unix_fds(connection, 1);
		if (!dbus_bus_register(connection, &error))
		{
			close_connection(connection);
			connection = NULL;
		}
	}
	dbus_error_free(&error);
	return connection;
}

static DBusMessage *bootstrap_call(DBusConnection *connection,
	DBusMessage *call)
{
	DBusMessage *reply = NULL;
	if (call)
	{
		dbus_message_set_auto_start(call, FALSE);
		reply = dbus_connection_send_with_reply_and_block(connection, call,
			1500, NULL);
		dbus_message_unref(call);
	}
	return reply;
}

static void *bootstrap_run(void *data)
{
	bootstrap *job = data;
	DBusConnection *session = open_bus(job->address);
	DBusMessage *call = NULL, *reply = NULL;
	const char *service = "org.a11y.Bus", *interface = "org.a11y.Status";
	const char *property = "IsEnabled", *address;
	dbus_bool_t enabled = FALSE;
	DBusMessageIter iter, variant;

	job->result = FORM_A11Y_UNAVAILABLE;
	if (!session)
		goto out;
	call = dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS,
		DBUS_INTERFACE_DBUS, "NameHasOwner");
	if (!call || !dbus_message_append_args(call, DBUS_TYPE_STRING, &service,
	    DBUS_TYPE_INVALID))
		goto out;
	reply = bootstrap_call(session, call);
	call = NULL;
	if (!reply || !dbus_message_get_args(reply, NULL, DBUS_TYPE_BOOLEAN,
	    &enabled, DBUS_TYPE_INVALID))
		goto out;
	if (!enabled)
	{
		job->result = FORM_A11Y_DISABLED;
		goto out;
	}
	dbus_message_unref(reply);
	reply = NULL;
	call = dbus_message_new_method_call(service, "/org/a11y/bus",
		DBUS_INTERFACE_PROPERTIES, "Get");
	if (!call || !dbus_message_append_args(call, DBUS_TYPE_STRING, &interface,
	    DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID))
		goto out;
	reply = bootstrap_call(session, call);
	call = NULL;
	if (!reply || !dbus_message_has_signature(reply, "v") ||
	    !dbus_message_iter_init(reply, &iter))
		goto out;
	dbus_message_iter_recurse(&iter, &variant);
	if (dbus_message_iter_get_arg_type(&variant) != DBUS_TYPE_BOOLEAN)
		goto out;
	dbus_message_iter_get_basic(&variant, &enabled);
	if (!enabled)
	{
		job->result = FORM_A11Y_DISABLED;
		goto out;
	}
	dbus_message_unref(reply);
	reply = bootstrap_call(session, dbus_message_new_method_call(service,
		"/org/a11y/bus", service, "GetAddress"));
	if (!reply || !dbus_message_get_args(reply, NULL, DBUS_TYPE_STRING,
	    &address, DBUS_TYPE_INVALID))
		goto out;
	job->connection = open_bus(address);
	if (job->connection)
		job->result = FORM_A11Y_EMBEDDING;
out:
	if (call)
		dbus_message_unref(call);
	if (reply)
		dbus_message_unref(reply);
	close_connection(session);
	/* Release/acquire transfers the connection and result. The worker never
 * touches them again, and the main owner may abandon its reference earlier. */
	atomic_store_explicit(&job->finished, true, memory_order_release);
	bootstrap_release(job);
	return NULL;
}

static void unavailable(form_accessibility *a)
{
	close_connection(a->connection);
	a->connection = NULL;
	a->status = FORM_A11Y_UNAVAILABLE;
	a->buffered = false;
	if (a->pending_message)
		dbus_message_unref(a->pending_message);
	a->pending_message = NULL;
	a->pending_bytes = a->queued_charge = 0;
	snapshots_clear(a);
}

static owned_node *find_node(form_accessibility *a, uint32_t id)
{
	return snapshot_find(a->current, id);
}

static void object_path(uint32_t id, char path[64])
{
	if (id)
		snprintf(path, 64, "/org/a11y/atspi/accessible/n%u", id);
	else
		snprintf(path, 64, "%s", FORM_ACCESSIBILITY_ROOT);
}

static bool append_reference(DBusMessageIter *iter, const char *bus,
	const char *path)
{
	DBusMessageIter structure;
	return dbus_message_iter_open_container(iter, DBUS_TYPE_STRUCT, NULL,
		&structure) &&
	    dbus_message_iter_append_basic(&structure, DBUS_TYPE_STRING, &bus) &&
	    dbus_message_iter_append_basic(&structure, DBUS_TYPE_OBJECT_PATH, &path) &&
	    dbus_message_iter_close_container(iter, &structure);
}

static bool append_node_reference(form_accessibility *a, DBusMessageIter *iter,
	uint32_t id)
{
	char path[64];
	object_path(id, path);
	return append_reference(iter, dbus_bus_get_unique_name(a->connection), path);
}

/* Charge complete serialized messages until libdbus reports its queue empty.
 * Its nonzero queue size is approximate; do not subtract it as exact credit. */
static bool queue_message(form_accessibility *a, DBusMessage *message,
	size_t bytes, bool embed)
{
	if (!a->connection || a->pending_message)
		goto failed;
	if (dbus_connection_get_outgoing_size(a->connection) == 0)
		a->queued_charge = 0;
	if (bytes > QUEUE_MAX - a->queued_charge)
	{
		a->pending_message = message;
		a->pending_bytes = bytes;
		a->pending_embed = embed;
		return true;
	}
	if (!dbus_connection_send(a->connection, message,
	    embed ? &a->embed_serial : NULL))
		goto failed;
	a->queued_charge += bytes;
	dbus_message_unref(message);
	return true;
failed:
	dbus_message_unref(message);
	unavailable(a);
	return false;
}

static bool send_message(form_accessibility *a, DBusMessage *message,
	dbus_uint32_t *serial)
{
	char *wire = NULL;
	int bytes = 0;
	bool valid = message && dbus_message_marshal(message, &wire, &bytes) &&
		bytes > 0 && bytes <= WIRE_MAX;

	dbus_free(wire);
	if (!valid)
	{
		if (message)
			dbus_message_unref(message);
		unavailable(a);
		return false;
	}
	a->turn_sent++;
	return queue_message(a, message, (size_t)bytes, serial != NULL);
}

static void pending_flush(form_accessibility *a)
{
	DBusMessage *message = a->pending_message;
	size_t bytes = a->pending_bytes;
	bool embed = a->pending_embed;

	if (message == NULL || !a->connection)
		return;
	a->pending_message = NULL;
	a->pending_bytes = 0;
	a->turn_sent++;
	queue_message(a, message, bytes, embed);
}

static void error_reply(form_accessibility *a, DBusMessage *call,
	const char *error, const char *reason)
{
	send_message(a, dbus_message_new_error(call, error, reason), NULL);
}

static bool append_string(DBusMessageIter *iter, const char *text)
{
	return dbus_message_iter_append_basic(iter, DBUS_TYPE_STRING, &text);
}

static size_t child_count(const form_accessibility *a, uint32_t id)
{
	owned_node *node = snapshot_find(a->current, id);

	return node ? node->children : 0;
}

/* A bounded bulk reply is optional in AT-SPI. Account conservatively for each
 * aligned (bus,path) reference before constructing its array. Indexed traversal
 * remains complete when a prohibitively large bulk request is refused. */
static bool bulk_children_fit(form_accessibility *a, uint32_t id)
{
	const char *bus = dbus_bus_get_unique_name(a->connection);
	size_t reference = 32 + strlen(bus ? bus : "") + 64;

	return child_count(a, id) <= (WIRE_MAX - 1024U) / reference;
}

static bool append_interfaces(DBusMessageIter *iter,
	const form_accessibility_node *node)
{
	DBusMessageIter array;
	if (!dbus_message_iter_open_container(iter, DBUS_TYPE_ARRAY, "s", &array) ||
	    !append_string(&array, A11Y "Accessible") ||
	    !append_string(&array, A11Y "Component"))
		return false;
	if ((!node->id && !append_string(&array, A11Y "Application")) ||
	    (node->activate && !append_string(&array, A11Y "Action")) ||
	    (node->selection && !append_string(&array, A11Y "Selection")) ||
	    (node->text && !append_string(&array, A11Y "Text")))
		return false;
	return dbus_message_iter_close_container(iter, &array);
}

static const char *property_signature(const form_accessibility_node *node,
	const char *interface, const char *property)
{
	bool supported = !strcmp(interface, A11Y "Accessible") ||
	    !strcmp(interface, A11Y "Component") ||
	    (!node->id && !strcmp(interface, A11Y "Application")) ||
	    (node->activate && !strcmp(interface, A11Y "Action")) ||
	    (node->selection && !strcmp(interface, A11Y "Selection")) ||
	    (node->text && !strcmp(interface, A11Y "Text"));
	if (!supported)
		return NULL;
	if (!strcmp(property, "version") && strcmp(interface, A11Y "Application"))
		return "u";
	if (!strcmp(interface, A11Y "Accessible"))
	{
		if (!strcmp(property, "Parent"))
			return "(so)";
		if (!strcmp(property, "ChildCount"))
			return "i";
		if (!strcmp(property, "Name") || !strcmp(property, "Description") ||
		    !strcmp(property, "Locale") || !strcmp(property, "AccessibleId"))
			return "s";
	}
	if (!node->id && !strcmp(interface, A11Y "Application"))
	{
		if (!strcmp(property, "InterfaceVersion"))
			return "u";
		if (!strcmp(property, "Id"))
			return "i";
		if (!strcmp(property, "ToolkitName") || !strcmp(property, "Version") ||
		    !strcmp(property, "ToolkitVersion") || !strcmp(property, "AtspiVersion"))
			return "s";
	}
	if (node->activate && !strcmp(interface, A11Y "Action") &&
	    !strcmp(property, "NActions"))
		return "i";
	if (node->selection && !strcmp(interface, A11Y "Selection") &&
	    !strcmp(property, "NSelectedChildren"))
		return "i";
	if (node->text && !strcmp(interface, A11Y "Text") &&
	    (!strcmp(property, "CharacterCount") || !strcmp(property, "CaretOffset")))
		return "i";
	return NULL;
}

static bool append_property(form_accessibility *a, DBusMessageIter *iter,
	const form_accessibility_node *node, const char *interface,
	const char *property)
{
	const char *signature = property_signature(node, interface, property);
	DBusMessageIter variant;
	int value = 0;
	unsigned int version = 0;
	const char *text = "";
	char identifier[32];

	if (!signature || !dbus_message_iter_open_container(iter,
	    DBUS_TYPE_VARIANT, signature, &variant))
		return false;
	if (!strcmp(signature, "(so)"))
	{
		bool ok = node->id ? append_node_reference(a, &variant, node->parent) :
		    append_reference(&variant, a->parent_bus,
			a->parent_path[0] ? a->parent_path : NULL_PATH);
		if (!ok)
			return false;
	}
	else if (!strcmp(signature, "i"))
	{
		if (!strcmp(property, "ChildCount"))
			value = child_count(a, node->id);
		else if (!strcmp(property, "Id"))
			value = a->application_id;
		else if (!strcmp(property, "NActions"))
			value = 1;
		else if (!strcmp(property, "NSelectedChildren"))
		{
			owned_node *parent = find_node(a, node->id);

			for (size_t i = 0; parent && i < parent->children; i++)
				if (a->nodes[a->current->children[parent->child_first + i]].
				    node.states & FORM_A11Y_STATE(23))
					value++;
		}
		else if (!strcmp(property, "CaretOffset"))
			value = node->caret;
		else
			form_accessibility_text(node->text, FORM_ACCESSIBILITY_TEXT_MAX,
				&value);
		if (!dbus_message_iter_append_basic(&variant, DBUS_TYPE_INT32, &value))
			return false;
	}
	else if (!strcmp(signature, "u"))
	{
		if (!dbus_message_iter_append_basic(&variant, DBUS_TYPE_UINT32, &version))
			return false;
	}
	else
	{
		if (!strcmp(property, "Name"))
			text = node->name;
		else if (!strcmp(property, "ToolkitName"))
			text = "FVWM-X native modules";
		else if (!strcmp(property, "ToolkitVersion") || !strcmp(property, "Version"))
			text = VERSION;
		else if (!strcmp(property, "AtspiVersion"))
			text = "2.1";
		else if (!strcmp(property, "AccessibleId"))
		{
			snprintf(identifier, sizeof(identifier), "%u", node->id);
			text = identifier;
		}
		if (!append_string(&variant, text))
			return false;
	}
	return dbus_message_iter_close_container(iter, &variant);
}

static bool properties(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *interface, *property;
	if (dbus_message_is_method_call(call, DBUS_INTERFACE_PROPERTIES, "Get"))
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_STRING, &interface,
		    DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID) ||
		    !property_signature(node, interface, property))
			return false;
		return append_property(a, out, node, interface, property);
	}
	if (dbus_message_is_method_call(call, DBUS_INTERFACE_PROPERTIES, "GetAll"))
	{
		const char *names[] = {"Name", "Description", "Parent", "ChildCount",
			"Locale", "AccessibleId", "ToolkitName", "Version",
			"ToolkitVersion", "AtspiVersion", "Id", "NActions",
			"CharacterCount", "CaretOffset", "NSelectedChildren",
			"version", "InterfaceVersion"};
		DBusMessageIter array;
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_STRING, &interface,
		    DBUS_TYPE_INVALID) || !dbus_message_iter_open_container(out,
		    DBUS_TYPE_ARRAY, "{sv}", &array))
			return false;
		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		{
			DBusMessageIter entry;
			if (!property_signature(node, interface, names[i]))
				continue;
			if (!dbus_message_iter_open_container(&array,
			    DBUS_TYPE_DICT_ENTRY, NULL, &entry) ||
			    !append_string(&entry, names[i]) ||
			    !append_property(a, &entry, node, interface, names[i]) ||
			    !dbus_message_iter_close_container(&array, &entry))
				return false;
		}
		return dbus_message_iter_close_container(out, &array);
	}
	if (!node->id && dbus_message_is_method_call(call,
	    DBUS_INTERFACE_PROPERTIES, "Set") &&
	    dbus_message_has_signature(call, "ssv"))
	{
		DBusMessageIter iter, variant;
		dbus_message_iter_init(call, &iter);
		dbus_message_iter_get_basic(&iter, &interface);
		dbus_message_iter_next(&iter);
		dbus_message_iter_get_basic(&iter, &property);
		dbus_message_iter_next(&iter);
		dbus_message_iter_recurse(&iter, &variant);
		if (strcmp(interface, A11Y "Application") || strcmp(property, "Id") ||
		    dbus_message_iter_get_arg_type(&variant) != DBUS_TYPE_INT32)
			return false;
		dbus_message_iter_get_basic(&variant, &a->application_id);
		return true;
	}
	return false;
}

static bool accessible(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *member = dbus_message_get_member(call);
	int index;
	if (!strcmp(member, "GetChildAtIndex"))
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &index,
		    DBUS_TYPE_INVALID) || index < 0)
			return false;
		owned_node *parent = find_node(a, node->id);

		if (!parent || (unsigned)index >= parent->children)
			return false;
		return append_node_reference(a, out, a->nodes[a->current->children[
			parent->child_first + (unsigned)index]].node.id);
	}
	if (!dbus_message_has_signature(call, ""))
		return false;
	if (!strcmp(member, "GetChildren"))
	{
		DBusMessageIter array;

		if (!bulk_children_fit(a, node->id))
			return false;
		if (!dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(so)",
		    &array))
			return false;
		owned_node *parent = find_node(a, node->id);

		for (size_t i = 0; parent && i < parent->children; i++)
			if (!append_node_reference(a, &array, a->nodes[
			    a->current->children[parent->child_first + i]].node.id))
				return false;
		return dbus_message_iter_close_container(out, &array);
	}
	if (!strcmp(member, "GetRole"))
		return dbus_message_iter_append_basic(out, DBUS_TYPE_UINT32, &node->role);
	if (!strcmp(member, "GetIndexInParent"))
	{
		owned_node *owned = find_node(a, node->id);

		index = node->id && owned ? (int)owned->sibling : -1;
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &index);
	}
	if (!strcmp(member, "GetApplication"))
		return append_node_reference(a, out, 0);
	if (!strcmp(member, "GetInterfaces"))
		return append_interfaces(out, node);
	if (!strcmp(member, "GetState"))
	{
		DBusMessageIter array;
		uint32_t words[] = {(uint32_t)node->states, node->states >> 32};
		if (!dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "u", &array))
			return false;
		for (size_t i = 0; i < 2; i++)
			if (!dbus_message_iter_append_basic(&array, DBUS_TYPE_UINT32, &words[i]))
				return false;
		return dbus_message_iter_close_container(out, &array);
	}
	if (!strcmp(member, "GetAttributes") || !strcmp(member, "GetRelationSet"))
	{
		DBusMessageIter array;
		return dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY,
			!strcmp(member, "GetAttributes") ? "{ss}" : "(ua(so))", &array) &&
		    dbus_message_iter_close_container(out, &array);
	}
	return false;
}

static bool action_method(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *member = dbus_message_get_member(call);
	int index;
	if (!strcmp(member, "GetActions") && dbus_message_has_signature(call, ""))
	{
		DBusMessageIter array, structure;
		return dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(sss)",
			&array) && dbus_message_iter_open_container(&array,
			DBUS_TYPE_STRUCT, NULL, &structure) &&
		    append_string(&structure, "activate") &&
		    append_string(&structure, "Activate control") &&
		    append_string(&structure, "") &&
		    dbus_message_iter_close_container(&array, &structure) &&
		    dbus_message_iter_close_container(out, &array);
	}
	if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &index,
	    DBUS_TYPE_INVALID) || index != 0)
		return false;
	if (!strcmp(member, "DoAction"))
	{
		uint64_t required = FORM_A11Y_STATE(8) | FORM_A11Y_STATE(24);
		dbus_bool_t result = (node->states & required) == required &&
		    a->action && a->action(a->context, node->id,
			FORM_A11Y_ACTIVATE, 0);
		return dbus_message_iter_append_basic(out, DBUS_TYPE_BOOLEAN, &result);
	}
	if (!strcmp(member, "GetName") || !strcmp(member, "GetLocalizedName"))
		return append_string(out, "activate");
	if (!strcmp(member, "GetDescription"))
		return append_string(out, "Activate control");
	if (!strcmp(member, "GetKeyBinding"))
		return append_string(out, "");
	return false;
}

static bool selection_method(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *member = dbus_message_get_member(call);
	bool get = !strcmp(member, "GetSelectedChild");
	bool query = !strcmp(member, "IsChildSelected");
	bool selected_only = get || !strcmp(member, "DeselectSelectedChild");
	bool all = !strcmp(member, "SelectAll");
	bool clear = !strcmp(member, "ClearSelection");
	enum form_accessibility_operation operation;
	dbus_bool_t result = false;
	uint32_t target = 0;
	int index = -1;

	if (all || clear)
	{
		if (!dbus_message_has_signature(call, ""))
			return false;
		target = node->id;
	}
	else
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &index,
		    DBUS_TYPE_INVALID))
			return false;
		owned_node *parent = find_node(a, node->id);

		for (size_t i = 0; parent && index >= 0 && i < parent->children; i++)
		{
			const form_accessibility_node *child = &a->nodes[
				a->current->children[parent->child_first + i]].node;
			bool selected = (child->states & FORM_A11Y_STATE(23)) != 0;

			if (selected_only && !selected)
				continue;
			if (index-- == 0)
			{
				target = child->id;
				result = selected;
				break;
			}
		}
	}
	if (get)
		return target ? append_node_reference(a, out, target) :
			append_reference(out, "", NULL_PATH);
	if (query)
		return dbus_message_iter_append_basic(out, DBUS_TYPE_BOOLEAN, &result);
	if (all)
		operation = FORM_A11Y_SELECT_ALL;
	else if (clear)
		operation = FORM_A11Y_CLEAR_SELECTION;
	else if (!strcmp(member, "SelectChild"))
		operation = FORM_A11Y_SELECT;
	else if (!strcmp(member, "DeselectChild") ||
	    !strcmp(member, "DeselectSelectedChild"))
		operation = FORM_A11Y_DESELECT;
	else
		return false;
	/* Copy target before the callback: it may publish a new owned tree.
	 * Subset indices above always resolve against the latest publication. */
	result = target != 0 && a->action &&
		a->action(a->context, target, operation, 0);
	return dbus_message_iter_append_basic(out, DBUS_TYPE_BOOLEAN, &result);
}

static bool component(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *member = dbus_message_get_member(call);
	int x = node->x, y = node->y;
	unsigned int coordinates;
	if (!strcmp(member, "GetExtents") || !strcmp(member, "GetPosition"))
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_UINT32, &coordinates,
		    DBUS_TYPE_INVALID) || coordinates > 2)
			return false;
		if (coordinates)
		{
			owned_node *origin = find_node(a, coordinates == 2 ? node->parent :
				(a->count > 1 ? a->nodes[1].node.id : 0));
			if (!origin || (int64_t)x - origin->node.x > INT_MAX ||
			    (int64_t)x - origin->node.x < INT_MIN ||
			    (int64_t)y - origin->node.y > INT_MAX ||
			    (int64_t)y - origin->node.y < INT_MIN)
				return false;
			x -= origin->node.x;
			y -= origin->node.y;
		}
		if (!strcmp(member, "GetExtents"))
		{
			DBusMessageIter structure;
			return dbus_message_iter_open_container(out, DBUS_TYPE_STRUCT,
				NULL, &structure) &&
			    dbus_message_iter_append_basic(&structure, DBUS_TYPE_INT32, &x) &&
			    dbus_message_iter_append_basic(&structure, DBUS_TYPE_INT32, &y) &&
			    dbus_message_iter_append_basic(&structure, DBUS_TYPE_INT32,
				&node->width) && dbus_message_iter_append_basic(&structure,
				DBUS_TYPE_INT32, &node->height) &&
			    dbus_message_iter_close_container(out, &structure);
		}
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &x) &&
		    dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &y);
	}
	if (!dbus_message_has_signature(call, ""))
		return false;
	if (!strcmp(member, "GetSize"))
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &node->width) &&
		    dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &node->height);
	if (!strcmp(member, "GrabFocus"))
	{
		dbus_bool_t result = node->focus &&
		    (node->states & FORM_A11Y_STATE(8)) && a->action &&
		    a->action(a->context, node->id, FORM_A11Y_FOCUS, 0);
		return dbus_message_iter_append_basic(out, DBUS_TYPE_BOOLEAN, &result);
	}
	if (!strcmp(member, "GetLayer"))
	{
		unsigned int layer = node->role == FORM_A11Y_DIALOG ||
		    node->role == FORM_A11Y_FRAME ? 7 : 3;
		return dbus_message_iter_append_basic(out, DBUS_TYPE_UINT32, &layer);
	}
	if (!strcmp(member, "GetMDIZOrder"))
	{
		int16_t order = -1;
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT16, &order);
	}
	if (!strcmp(member, "GetAlpha"))
	{
		double alpha = 1.0;
		return dbus_message_iter_append_basic(out, DBUS_TYPE_DOUBLE, &alpha);
	}
	return false;
}

static bool text_method(form_accessibility *a, DBusMessage *call,
	DBusMessageIter *out, const form_accessibility_node *node)
{
	const char *member = dbus_message_get_member(call);
	int start, end;
	size_t offset, bytes;
	char text[FORM_ACCESSIBILITY_TEXT_MAX + 1];
	if (!strcmp(member, "GetText"))
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &start,
		    DBUS_TYPE_INT32, &end, DBUS_TYPE_INVALID) ||
		    !form_accessibility_range(node->text, start, end, &offset, &bytes))
			return false;
		memcpy(text, node->text + offset, bytes);
		text[bytes] = '\0';
		return append_string(out, text);
	}
	if (!strcmp(member, "SetCaretOffset"))
	{
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &start,
		    DBUS_TYPE_INVALID))
			return false;
		dbus_bool_t result = node->set_caret && a->action &&
		    form_accessibility_range(node->text, start, start, &offset, &bytes) &&
		    a->action(a->context, node->id, FORM_A11Y_CARET, start);
		return dbus_message_iter_append_basic(out, DBUS_TYPE_BOOLEAN, &result);
	}
	if (!strcmp(member, "GetCharacterAtOffset"))
	{
		uint32_t scalar;
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &start,
		    DBUS_TYPE_INVALID) || start == INT_MAX ||
		    !form_accessibility_range(node->text, start, start + 1, &offset, &bytes))
			return false;
		font_text_utf8((const unsigned char *)node->text + offset, bytes, &scalar);
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &scalar);
	}
	if (!strcmp(member, "GetStringAtOffset"))
	{
		unsigned int granularity;
		int characters;
		if (!dbus_message_get_args(call, NULL, DBUS_TYPE_INT32, &start,
		    DBUS_TYPE_UINT32, &granularity, DBUS_TYPE_INVALID) ||
		    !form_accessibility_text(node->text,
			FORM_ACCESSIBILITY_TEXT_MAX, &characters) ||
		    start < 0 || start >= characters ||
		    (granularity != 0 && granularity != 3 && granularity != 4))
			return false;
		end = start + 1;
		if (granularity != 0)
		{
			/* Native Form input is single-line; literal label text can
			 * contain newlines. Do not invent Unicode word boundaries. */
			size_t position = 0, length = strlen(node->text);
			int line_start = 0;
			for (int character = 0; character < characters; character++)
			{
				uint32_t scalar;
				position += font_text_utf8(
					(const unsigned char *)node->text + position,
					length - position, &scalar);
				if (scalar == '\n')
				{
					if (character >= start)
					{
						end = character + 1;
						break;
					}
					line_start = character + 1;
				}
				end = characters;
			}
			start = line_start;
		}
		if (!form_accessibility_range(node->text, start, end, &offset, &bytes))
			return false;
		memcpy(text, node->text + offset, bytes);
		text[bytes] = '\0';
		return append_string(out, text) &&
		    dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &start) &&
		    dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &end);
	}
	if (!strcmp(member, "GetNSelections") && dbus_message_has_signature(call, ""))
	{
		int count = 0;
		return dbus_message_iter_append_basic(out, DBUS_TYPE_INT32, &count);
	}
	return false;
}

static void method(form_accessibility *a, DBusMessage *call)
{
	uint32_t id;
	owned_node *owned;
	DBusMessage *reply;
	DBusMessageIter out;
	const char *interface = dbus_message_get_interface(call);
	bool ok = false;
	if (interface && !strcmp(interface, A11Y "Cache"))
	{
		/* Cache is an optional bulk optimization. Libatspi probes it even
		 * when GetInterfaces never advertises it. A missing cache is not a
		 * retired control; direct Accessible queries remain authoritative. */
		error_reply(a, call, DBUS_ERROR_UNKNOWN_INTERFACE,
			"Cache is not exported; query Accessible objects directly");
		return;
	}
	if (!form_accessibility_path(dbus_message_get_path(call), &id) ||
	    !(owned = find_node(a, id)))
	{
		error_reply(a, call, DBUS_ERROR_UNKNOWN_OBJECT, "Control has retired");
		return;
	}
	if (!interface || !(reply = dbus_message_new_method_return(call)))
	{
		unavailable(a);
		return;
	}
	dbus_message_iter_init_append(reply, &out);
	/* A callback may publish or retire the tree. Keep one local scalar/view
 * copy and never dereference owned storage after invoking the callback. */
	form_accessibility_node node = owned->node;
	if (!strcmp(interface, DBUS_INTERFACE_PROPERTIES))
		ok = properties(a, call, &out, &node);
	else if (!strcmp(interface, A11Y "Accessible"))
		ok = accessible(a, call, &out, &node);
	else if (!strcmp(interface, A11Y "Component"))
		ok = component(a, call, &out, &node);
	else if (node.activate && !strcmp(interface, A11Y "Action"))
		ok = action_method(a, call, &out, &node);
	else if (node.selection && !strcmp(interface, A11Y "Selection"))
		ok = selection_method(a, call, &out, &node);
	else if (node.text && !strcmp(interface, A11Y "Text"))
		ok = text_method(a, call, &out, &node);
	else if (!node.id && !strcmp(interface, A11Y "Application") &&
	    dbus_message_is_method_call(call, A11Y "Application",
		"GetApplicationBusAddress") && dbus_message_has_signature(call, ""))
		ok = append_string(&out, "");
	if (ok)
		send_message(a, reply, NULL);
	else
	{
		dbus_message_unref(reply);
		error_reply(a, call, DBUS_ERROR_NOT_SUPPORTED,
			"Unsupported method, property, coordinate or argument range");
	}
}

static void event_value(form_accessibility *a, uint32_t id, const char *member,
	const char *detail, int first, int second, const char *signature,
	const void *value)
{
	char path[64];
	DBusMessage *message;
	DBusMessageIter iter, variant, dictionary;
	if (!a->connection || a->status != FORM_A11Y_READY)
		return;
	object_path(id, path);
	message = dbus_message_new_signal(path, A11Y "Event.Object", member);
	if (!message)
	{
		unavailable(a);
		return;
	}
	dbus_message_iter_init_append(message, &iter);
	if (!append_string(&iter, detail) ||
	    !dbus_message_iter_append_basic(&iter, DBUS_TYPE_INT32, &first) ||
	    !dbus_message_iter_append_basic(&iter, DBUS_TYPE_INT32, &second) ||
	    !dbus_message_iter_open_container(&iter, DBUS_TYPE_VARIANT,
		signature, &variant))
		goto failed;
	if (!strcmp(signature, "s"))
	{
		if (!append_string(&variant, value))
			goto failed;
	}
	else if (!strcmp(signature, "(so)"))
	{
		if (!append_node_reference(a, &variant, *(const uint32_t *)value))
			goto failed;
	}
	else if (!strcmp(signature, "(iiii)"))
	{
		DBusMessageIter structure;
		const int *bounds = value;
		if (!dbus_message_iter_open_container(&variant, DBUS_TYPE_STRUCT,
		    NULL, &structure))
			goto failed;
		for (unsigned int i = 0; i < 4; i++)
			if (!dbus_message_iter_append_basic(&structure,
			    DBUS_TYPE_INT32, &bounds[i]))
				goto failed;
		if (!dbus_message_iter_close_container(&variant, &structure))
			goto failed;
	}
	if (!dbus_message_iter_close_container(&iter, &variant) ||
	    !dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY,
		"{sv}", &dictionary) ||
	    !dbus_message_iter_close_container(&iter, &dictionary))
		goto failed;
	send_message(a, message, NULL);
	return;
failed:
	dbus_message_unref(message);
	unavailable(a);
}

static void event(form_accessibility *a, uint32_t id, const char *member,
	const char *detail, int value)
{
	event_value(a, id, member, detail, value, 0, "s", "");
}


form_accessibility *form_accessibility_new(const char *session_address,
	form_accessibility_action action, void *context)
{
	form_accessibility *a = fxcalloc(1, sizeof(*a));
	pthread_t thread;
	pthread_attr_t attributes;
	a->action = action;
	a->context = context;
	a->status = FORM_A11Y_DISABLED;
	if (!session_address)
		return a;
	if (pthread_once(&threads_once, initialize_threads) || !threads_ready ||
	    pthread_attr_init(&attributes))
	{
		a->status = FORM_A11Y_UNAVAILABLE;
		return a;
	}
	if (!address_valid(session_address))
	{
		pthread_attr_destroy(&attributes);
		return a;
	}
	a->job = fxcalloc(1, sizeof(*a->job));
	atomic_init(&a->job->references, 2);
	atomic_init(&a->job->finished, false);
	memcpy(a->job->address, session_address, strlen(session_address) + 1);
	if (pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) ||
	    pthread_create(&thread, &attributes, bootstrap_run, a->job))
	{
		bootstrap_release(a->job);
		bootstrap_release(a->job);
		a->job = NULL;
		a->status = FORM_A11Y_UNAVAILABLE;
	}
	else
		a->status = FORM_A11Y_STARTING;
	pthread_attr_destroy(&attributes);
	return a;
}

void form_accessibility_destroy(form_accessibility *a)
{
	if (!a)
		return;
	if (a->job)
		bootstrap_release(a->job);
	close_connection(a->connection);
	if (a->pending_message)
		dbus_message_unref(a->pending_message);
	snapshots_clear(a);
	free(a);
}

static bool node_equal(const form_accessibility_node *a,
	const form_accessibility_node *b)
{
	return a->id == b->id && a->parent == b->parent && a->role == b->role &&
	    a->states == b->states && a->x == b->x && a->y == b->y &&
	    a->width == b->width && a->height == b->height &&
	    a->caret == b->caret && a->activate == b->activate &&
	    a->focus == b->focus && a->set_caret == b->set_caret &&
	    a->selection == b->selection &&
	    !strcmp(a->name, b->name) && (!!a->text == !!b->text) &&
	    (!a->text || !strcmp(a->text, b->text));
}

static bool snapshot_matches(const owned_snapshot *snapshot,
	const form_accessibility_node *nodes, size_t count)
{
	if (snapshot == NULL || snapshot->count != count)
		return false;
	for (size_t i = 0; i < count; i++)
		if (!node_equal(&snapshot->nodes[i].node, &nodes[i]))
			return false;
	return true;
}

static bool selected_children_equal(const owned_snapshot *old,
	const owned_snapshot *next, const owned_node *left,
	const owned_node *right)
{
	size_t first = 0, second = 0;

	for (;;)
	{
		const form_accessibility_node *a = NULL, *b = NULL;

		while (left && first < left->children)
		{
			a = &old->nodes[old->children[left->child_first + first++]].node;
			if (a->states & FORM_A11Y_STATE(23))
				break;
			a = NULL;
		}
		while (right && second < right->children)
		{
			b = &next->nodes[next->children[
				right->child_first + second++]].node;
			if (b->states & FORM_A11Y_STATE(23))
				break;
			b = NULL;
		}
		if (a == NULL || b == NULL)
			return a == b;
		if (a->id != b->id)
			return false;
	}
}

static void transition_begin(form_accessibility *a)
{
	const owned_snapshot *old = a->from, *next = a->to;
	unsigned char *flags = fxcalloc(old->count + next->count, 1);
	unsigned char *added = flags + old->count;
	size_t left = 0, right = 0, total = 0;
	size_t used[EVENT_DONE] = {0};

	free(a->changes);
	memset(a->change_count, 0, sizeof(a->change_count));
	/* Merge the existing sorted indexes once. Every child sequence is compared
	 * at most once, so unchanged large trees incur no per-turn cursor scans. */
	while (left < old->count || right < next->count)
	{
		const node_index *a_index = left < old->count ? &old->index[left] : NULL;
		const node_index *b_index = right < next->count ? &next->index[right] : NULL;
		const owned_node *before = a_index ? &old->nodes[a_index->position] : NULL;
		const owned_node *after = b_index ? &next->nodes[b_index->position] : NULL;

		if (a_index && (!b_index || a_index->id < b_index->id))
		{
			flags[a_index->position] |= 1U << EVENT_REMOVE;
			a->change_count[EVENT_REMOVE]++;
			left++;
			continue;
		}
		if (!a_index || a_index->id > b_index->id)
		{
			if (b_index->position != 0)
			{
				added[b_index->position] |= 1U << EVENT_ADD;
				a->change_count[EVENT_ADD]++;
			}
			before = NULL;
		}
		else
		{
			if (!node_equal(&before->node, &after->node))
			{
				flags[a_index->position] |= 1U << EVENT_CHANGE;
				a->change_count[EVENT_CHANGE]++;
			}
			left++;
		}
		if (after->node.selection &&
		    !selected_children_equal(old, next, before, after))
		{
			added[b_index->position] |= 1U << EVENT_SELECTION;
			a->change_count[EVENT_SELECTION]++;
		}
		right++;
	}
	/* Counts are bounded by admitted snapshots: remove+change <= old count,
	 * add+selection <= twice next count. Preserve source/sibling order. */
	for (unsigned int phase = EVENT_REMOVE; phase < EVENT_DONE; phase++)
	{
		a->change_first[phase] = total;
		total += a->change_count[phase];
	}
	a->changes = total ? fxcalloc(total, sizeof(*a->changes)) : NULL;
	for (size_t i = 0; i < old->count; i++)
		for (unsigned int phase = EVENT_REMOVE; phase <= EVENT_CHANGE; phase++)
			if (flags[i] & (1U << phase))
				a->changes[a->change_first[phase] + used[phase]++] = (uint32_t)i;
	for (size_t i = 0; i < next->count; i++)
		for (unsigned int phase = EVENT_ADD; phase <= EVENT_SELECTION; phase++)
			if (added[i] & (1U << phase))
				a->changes[a->change_first[phase] + used[phase]++] = (uint32_t)i;
	free(flags);
	a->cursor = (event_cursor){.phase = EVENT_REMOVE,
		.position = a->change_count[EVENT_REMOVE]};
}

/* One inspection or one event per step. Removed siblings run backwards and
 * children precede their retired parents; additions run parent-first forwards.
 * Cursor snapshots survive callbacks and newer complete current publications. */
static void transition_step(form_accessibility *a)
{
	event_cursor *cursor = &a->cursor;
	const form_accessibility_node *old, *next;
	owned_node *match;
	size_t position;

	if (a->from == NULL || a->to == NULL)
		return;
	switch (cursor->phase)
	{
	case EVENT_REMOVE:
		if (cursor->position == 0)
		{
			cursor->phase = EVENT_CHANGE;
			cursor->step = 0;
			return;
		}
		position = a->changes[a->change_first[EVENT_REMOVE] +
			cursor->position - 1];
		old = &a->from->nodes[position].node;
		if (cursor->step++ == 0)
		{
			event(a, old->id, "StateChanged", "defunct", 1);
			return;
		}
		cursor->position--;
		cursor->step = 0;
		if (old->id)
			event_value(a, old->parent, "ChildrenChanged", "remove",
				a->from->nodes[position].sibling,
				0, "(so)", &old->id);
		return;
	case EVENT_CHANGE:
		if (cursor->position == a->change_count[EVENT_CHANGE])
		{
			cursor->phase = EVENT_ADD;
			cursor->position = 0;
			cursor->step = 0;
			return;
		}
		position = a->changes[a->change_first[EVENT_CHANGE] + cursor->position];
		old = &a->from->nodes[position].node;
		match = snapshot_find(a->to, old->id);
		next = &match->node;
		if (cursor->step < 6)
		{
			const struct { unsigned int bit; const char *name; } states[] = {
				{4, "checked"}, {8, "enabled"}, {12, "focused"},
				{23, "selected"}, {25, "showing"}, {30, "visible"}};
			unsigned int step = cursor->step++;

			if ((old->states ^ next->states) & FORM_A11Y_STATE(states[step].bit))
				event(a, old->id, "StateChanged", states[step].name,
					!!(next->states & FORM_A11Y_STATE(states[step].bit)));
			return;
		}
		switch (cursor->step++)
		{
		case 6:
			if (old->caret != next->caret && next->text)
				event(a, old->id, "TextCaretMoved", "", next->caret);
			return;
		case 7:
			if (strcmp(old->name, next->name))
				event_value(a, old->id, "PropertyChange", "accessible-name",
					0, 0, "s", next->name);
			return;
		case 8:
		case 9:
			if (old->text && next->text && strcmp(old->text, next->text))
			{
				bool insertion = cursor->step == 10;
				const char *text = insertion ? next->text : old->text;
				int length;

				form_accessibility_text(text, FORM_ACCESSIBILITY_TEXT_MAX,
					&length);
				event_value(a, old->id, "TextChanged",
					insertion ? "insert" : "delete", 0, length, "s", text);
			}
			return;
		case 10:
			if (old->x != next->x || old->y != next->y ||
			    old->width != next->width || old->height != next->height)
			{
				int bounds[] = {next->x, next->y, next->width, next->height};

				event_value(a, old->id, "BoundsChanged", "", 0, 0,
					"(iiii)", bounds);
			}
			return;
		default:
			cursor->position++;
			cursor->step = 0;
			return;
		}
	case EVENT_ADD:
		if (cursor->position == a->change_count[EVENT_ADD])
		{
			cursor->phase = EVENT_SELECTION;
			cursor->position = 0;
			return;
		}
		position = a->changes[a->change_first[EVENT_ADD] + cursor->position++];
		match = &a->to->nodes[position];
		next = &match->node;
		event_value(a, next->parent, "ChildrenChanged", "add",
			match->sibling, 0, "(so)", &next->id);
		return;
	case EVENT_SELECTION:
		if (cursor->position < a->change_count[EVENT_SELECTION])
		{
			position = a->changes[a->change_first[EVENT_SELECTION] +
				cursor->position++];
			next = &a->to->nodes[position].node;
			event(a, next->id, "SelectionChanged", "", 0);
			return;
		}
		snapshot_free(a->from);
		a->from = NULL;
		if (a->current == a->to)
		{
			a->to = NULL;
			free(a->changes);
			a->changes = NULL;
			cursor->phase = EVENT_DONE;
		}
		else
		{
			a->from = a->to;
			a->to = a->current;
			transition_begin(a);
		}
		return;
	case EVENT_DONE:
		return;
	}
}

bool form_accessibility_publish(form_accessibility *a,
	const form_accessibility_node *nodes, size_t count)
{
	owned_snapshot *copy;

	if (a == NULL)
		return false;
	if (!form_accessibility_nodes(nodes, count))
	{
		unavailable(a);
		return false;
	}
	if (count == 0)
	{
		if (a->job)
		{
			bootstrap_release(a->job);
			a->job = NULL;
		}
		close_connection(a->connection);
		a->connection = NULL;
		if (a->pending_message)
			dbus_message_unref(a->pending_message);
		a->pending_message = NULL;
		a->pending_bytes = a->queued_charge = 0;
		snapshots_clear(a);
		if (a->status != FORM_A11Y_UNAVAILABLE)
			a->status = FORM_A11Y_DISABLED;
		a->buffered = false;
		return true;
	}
	if (a->status == FORM_A11Y_DISABLED || a->status == FORM_A11Y_UNAVAILABLE)
		return true;
	if (snapshot_matches(a->current, nodes, count))
		return true;
	/* Retire rather than silently discard a publication while a complete
	 * ordered transition and its one waiting successor already occupy slots. */
	if (a->to && a->current != a->to)
	{
		unavailable(a);
		return false;
	}
	copy = snapshot_new(nodes, count);
	if (copy == NULL)
	{
		unavailable(a);
		return false;
	}
	if (a->status != FORM_A11Y_READY || a->current == NULL)
	{
		snapshot_free(a->current);
		a->current = copy;
	}
	else if (a->to == NULL)
	{
		a->from = a->current;
		a->to = a->current = copy;
		transition_begin(a);
	}
	else
		a->current = copy;
	a->nodes = copy->nodes;
	a->count = copy->count;
	return true;
}

void form_accessibility_service(form_accessibility *a)
{
	if (!a)
		return;
	a->turn_sent = 0;
	if (a->job && atomic_load_explicit(&a->job->finished, memory_order_acquire))
	{
		a->connection = a->job->connection;
		a->job->connection = NULL;
		a->status = a->job->result;
		bootstrap_release(a->job);
		a->job = NULL;
		if (a->connection)
		{
			DBusMessage *call = dbus_message_new_method_call(
				"org.a11y.atspi.Registry", FORM_ACCESSIBILITY_ROOT,
				A11Y "Socket", "Embed");
			DBusMessageIter iter;
			if (!call)
			{
				unavailable(a);
				return;
			}
			dbus_message_set_auto_start(call, FALSE);
			dbus_message_iter_init_append(call, &iter);
			if (!append_node_reference(a, &iter, 0))
			{
				dbus_message_unref(call);
				unavailable(a);
				return;
			}
			send_message(a, call, &a->embed_serial);
			a->embed_deadline = monotonic_time() + 3.0;
		}
	}
	if (!a->connection)
		return;
	if (!dbus_connection_read_write(a->connection, 0))
	{
		unavailable(a);
		return;
	}
	pending_flush(a);
	double started = monotonic_time();
	for (unsigned int inspected = 0; inspected < 128 && a->connection &&
	    !a->pending_message && a->turn_sent < TURN_MAX &&
	    monotonic_time() - started < 0.005; inspected++)
	{
		DBusMessage *message;

		if (a->status == FORM_A11Y_READY && a->to)
			transition_step(a);
		if (!a->connection || a->pending_message || a->turn_sent >= TURN_MAX)
			break;
		/* A waiting publication occupies the last snapshot slot. Drain the
		 * older transition before executing another call that may publish;
		 * queued calls remain owned by libdbus and are never replayed. */
		if (a->to && a->current != a->to)
			continue;
		message = dbus_connection_pop_message(a->connection);
		if (!message)
		{
			if (a->to)
				continue;
			break;
		}
		if (a->embed_serial && dbus_message_get_reply_serial(message) ==
		    a->embed_serial)
		{
			DBusMessageIter iter, structure;
			const char *bus, *path;
			if (dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_RETURN ||
			    !dbus_message_has_signature(message, "(so)"))
				unavailable(a);
			else
			{
				dbus_message_iter_init(message, &iter);
				dbus_message_iter_recurse(&iter, &structure);
				dbus_message_iter_get_basic(&structure, &bus);
				dbus_message_iter_next(&structure);
				dbus_message_iter_get_basic(&structure, &path);
				if (strlen(bus) >= sizeof(a->parent_bus) ||
				    strlen(path) >= sizeof(a->parent_path))
					unavailable(a);
				else
				{
					strcpy(a->parent_bus, bus);
					strcpy(a->parent_path, path);
					a->status = FORM_A11Y_READY;
					a->embed_serial = 0;
				}
			}
		}
		else if (dbus_message_get_type(message) == DBUS_MESSAGE_TYPE_METHOD_CALL)
			method(a, message);
		dbus_message_unref(message);
	}
	if (a->connection)
	{
		dbus_connection_read_write(a->connection, 0);
		a->buffered = dbus_connection_get_dispatch_status(a->connection) ==
			DBUS_DISPATCH_DATA_REMAINS;
		if (a->status == FORM_A11Y_EMBEDDING && monotonic_time() >= a->embed_deadline)
			unavailable(a);
	}
}

int form_accessibility_fd(const form_accessibility *a)
{
	int descriptor = -1;
	if (a && a->connection)
		dbus_connection_get_unix_fd(a->connection, &descriptor);
	return descriptor;
}

short form_accessibility_events(const form_accessibility *a)
{
	return POLLIN | (a && a->connection &&
		dbus_connection_get_outgoing_size(a->connection) ? POLLOUT : 0);
}

int form_accessibility_timeout(const form_accessibility *a)
{
	if (!a)
		return -1;
	if (!a->pending_message && (a->buffered || a->to))
		return 0;
	if (a->pending_message && a->connection &&
	    dbus_connection_get_outgoing_size(a->connection) == 0)
		return 0;
	return a->status == FORM_A11Y_STARTING || a->status == FORM_A11Y_EMBEDDING ?
		100 : -1;
}

enum form_accessibility_status form_accessibility_state(
	const form_accessibility *a)
{
	return a ? a->status : FORM_A11Y_DISABLED;
}

#else
struct form_accessibility { int unused; };
form_accessibility *form_accessibility_new(const char *address,
	form_accessibility_action action, void *context)
{
	(void)address; (void)action; (void)context;
	return NULL;
}
void form_accessibility_destroy(form_accessibility *a) { (void)a; }
bool form_accessibility_publish(form_accessibility *a,
	const form_accessibility_node *nodes, size_t count)
{
	(void)a;
	return form_accessibility_nodes(nodes, count);
}
void form_accessibility_service(form_accessibility *a) { (void)a; }
int form_accessibility_fd(const form_accessibility *a) { (void)a; return -1; }
short form_accessibility_events(const form_accessibility *a)
{
	(void)a;
	return 0;
}
int form_accessibility_timeout(const form_accessibility *a)
{
	(void)a;
	return -1;
}
enum form_accessibility_status form_accessibility_state(
	const form_accessibility *a)
{
	(void)a;
	return FORM_A11Y_DISABLED;
}
#endif
