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
	    count < 0 || (unsigned)count > FORM_ACCESSIBILITY_MAX || *next_id == 0 ||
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
	    (unsigned)count > FORM_ACCESSIBILITY_MAX || rows->first_id == 0 ||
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

bool form_accessibility_nodes(const form_accessibility_node *nodes,
	size_t count)
{
	if (count > FORM_ACCESSIBILITY_MAX || (count && !nodes))
		return false;
	for (size_t i = 0; i < count; i++)
	{
		int characters;
		bool parent_found = i == 0;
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
		if (!nodes[i].text && nodes[i].set_caret)
			return false;
		if (nodes[i].selection && nodes[i].role != FORM_A11Y_LIST)
			return false;
		for (size_t j = 0; j < i; j++)
		{
			if (nodes[j].id == nodes[i].id)
				return false;
			if (nodes[j].id == nodes[i].parent)
				parent_found = true;
		}
		if (!parent_found)
			return false;
	}
	return true;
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
	char name[FORM_ACCESSIBILITY_NAME_MAX + 1];
	char text[FORM_ACCESSIBILITY_TEXT_MAX + 1];
} owned_node;

struct form_accessibility
{
	bootstrap *job;
	DBusConnection *connection;
	form_accessibility_action action;
	void *context;
	owned_node *nodes;
	size_t count;
	enum form_accessibility_status status;
	dbus_uint32_t embed_serial;
	int application_id;
	double embed_deadline;
	char parent_bus[256], parent_path[256];
	bool buffered;
};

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
}

static owned_node *find_node(form_accessibility *a, uint32_t id)
{
	for (size_t i = 0; i < a->count; i++)
		if (a->nodes[i].node.id == id)
			return &a->nodes[i];
	return NULL;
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

static bool send_message(form_accessibility *a, DBusMessage *message,
	dbus_uint32_t *serial)
{
	bool sent = message && a->connection &&
	    dbus_connection_get_outgoing_size(a->connection) < QUEUE_MAX &&
	    dbus_connection_send(a->connection, message, serial);
	if (message)
		dbus_message_unref(message);
	if (!sent)
		unavailable(a);
	return sent;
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
	size_t count = 0;
	for (size_t i = 1; i < a->count; i++)
		if (a->nodes[i].node.parent == id)
			count++;
	return count;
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
			for (size_t i = 1; i < a->count; i++)
				if (a->nodes[i].node.parent == node->id &&
				    (a->nodes[i].node.states & FORM_A11Y_STATE(23)))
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
		for (size_t i = 1; i < a->count; i++)
			if (a->nodes[i].node.parent == node->id && !index--)
				return append_node_reference(a, out, a->nodes[i].node.id);
		return false;
	}
	if (!dbus_message_has_signature(call, ""))
		return false;
	if (!strcmp(member, "GetChildren"))
	{
		DBusMessageIter array;
		if (!dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(so)",
		    &array))
			return false;
		for (size_t i = 1; i < a->count; i++)
			if (a->nodes[i].node.parent == node->id &&
			    !append_node_reference(a, &array, a->nodes[i].node.id))
				return false;
		return dbus_message_iter_close_container(out, &array);
	}
	if (!strcmp(member, "GetRole"))
		return dbus_message_iter_append_basic(out, DBUS_TYPE_UINT32, &node->role);
	if (!strcmp(member, "GetIndexInParent"))
	{
		index = node->id ? 0 : -1;
		for (size_t i = 1; i < a->count && a->nodes[i].node.id != node->id; i++)
			if (a->nodes[i].node.parent == node->parent)
				index++;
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
		for (size_t i = 1; index >= 0 && i < a->count; i++)
		{
			const form_accessibility_node *child = &a->nodes[i].node;
			bool selected = (child->states & FORM_A11Y_STATE(23)) != 0;

			if (child->parent != node->id || (selected_only && !selected))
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

static int sibling_index(const owned_node *nodes, size_t position)
{
	int index = 0;
	for (size_t i = 1; i < position; i++)
		if (nodes[i].node.parent == nodes[position].node.parent)
			index++;
	return index;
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
	free(a->nodes);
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

static bool selected_children_equal(const owned_node *old, size_t old_count,
	const owned_node *next, size_t next_count, uint32_t parent)
{
	size_t old_index = 0, next_index = 0;

	for (;;)
	{
		while (old_index < old_count &&
		    (old[old_index].node.parent != parent ||
		     !(old[old_index].node.states & FORM_A11Y_STATE(23))))
			old_index++;
		while (next_index < next_count &&
		    (next[next_index].node.parent != parent ||
		     !(next[next_index].node.states & FORM_A11Y_STATE(23))))
			next_index++;
		if (old_index == old_count || next_index == next_count)
			return old_index == old_count && next_index == next_count;
		if (old[old_index++].node.id != next[next_index++].node.id)
			return false;
	}
}

bool form_accessibility_publish(form_accessibility *a,
	const form_accessibility_node *nodes, size_t count)
{
	owned_node *copy;
	if (!a || !form_accessibility_nodes(nodes, count))
	{
		if (a)
		{
			a->count = 0;
			if (a->job)
			{
				bootstrap_release(a->job);
				a->job = NULL;
			}
			unavailable(a);
		}
		return false;
	}
	if (a->status == FORM_A11Y_DISABLED || a->status == FORM_A11Y_UNAVAILABLE)
		return true;
	if (count && count == a->count)
	{
		size_t i;
		for (i = 0; i < count; i++)
			if (!node_equal(&a->nodes[i].node, &nodes[i]))
				break;
		if (i == count)
			return true;
	}
	copy = count ? fxcalloc(count, sizeof(*copy)) : NULL;
	for (size_t i = 0; i < count; i++)
	{
		copy[i].node = nodes[i];
		memcpy(copy[i].name, nodes[i].name, strlen(nodes[i].name) + 1);
		copy[i].node.name = copy[i].name;
		if (nodes[i].text)
		{
			memcpy(copy[i].text, nodes[i].text, strlen(nodes[i].text) + 1);
			copy[i].node.text = copy[i].text;
		}
	}
	for (size_t i = 0; i < a->count; i++)
	{
		const form_accessibility_node *old = &a->nodes[i].node, *next = NULL;
		for (size_t j = 0; j < count; j++)
			if (copy[j].node.id == old->id)
				next = &copy[j].node;
		if (!next)
		{
			event(a, old->id, "StateChanged", "defunct", 1);
			if (old->id)
				event_value(a, old->parent, "ChildrenChanged", "remove",
					sibling_index(a->nodes, i), 0, "(so)", &old->id);
		}
		else
		{
			const struct { unsigned int bit; const char *name; } states[] = {
				{4, "checked"}, {8, "enabled"}, {12, "focused"},
				{23, "selected"}, {25, "showing"}, {30, "visible"}};
			for (size_t j = 0; j < sizeof(states) / sizeof(states[0]); j++)
				if ((old->states ^ next->states) & FORM_A11Y_STATE(states[j].bit))
					event(a, old->id, "StateChanged", states[j].name,
						!!(next->states & FORM_A11Y_STATE(states[j].bit)));
			if (old->caret != next->caret && next->text)
				event(a, old->id, "TextCaretMoved", "", next->caret);
			if (strcmp(old->name, next->name))
				event_value(a, old->id, "PropertyChange", "accessible-name",
					0, 0, "s", next->name);
			if (old->text && next->text && strcmp(old->text, next->text))
			{
				int length;
				form_accessibility_text(old->text,
					FORM_ACCESSIBILITY_TEXT_MAX, &length);
				event_value(a, old->id, "TextChanged", "delete", 0,
					length, "s", old->text);
				form_accessibility_text(next->text,
					FORM_ACCESSIBILITY_TEXT_MAX, &length);
				event_value(a, old->id, "TextChanged", "insert", 0,
					length, "s", next->text);
			}
			if (old->x != next->x || old->y != next->y ||
			    old->width != next->width || old->height != next->height)
			{
				int bounds[] = {next->x, next->y, next->width, next->height};
				event_value(a, old->id, "BoundsChanged", "", 0, 0,
					"(iiii)", bounds);
			}
		}
	}
	for (size_t i = 1; i < count; i++)
		if (!find_node(a, copy[i].node.id))
			event_value(a, copy[i].node.parent, "ChildrenChanged", "add",
				sibling_index(copy, i), 0, "(so)", &copy[i].node.id);
	for (size_t i = 1; i < count; i++)
		if (copy[i].node.selection && !selected_children_equal(a->nodes,
		    a->count, copy, count, copy[i].node.id))
			event(a, copy[i].node.id, "SelectionChanged", "", 0);
	free(a->nodes);
	a->nodes = copy;
	a->count = count;
	if (!count)
	{
		if (a->job)
		{
			bootstrap_release(a->job);
			a->job = NULL;
		}
		close_connection(a->connection);
		a->connection = NULL;
		a->status = FORM_A11Y_DISABLED;
		a->buffered = false;
	}
	return true;
}

void form_accessibility_service(form_accessibility *a)
{
	if (!a)
		return;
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
	for (unsigned int i = 0; i < TURN_MAX && a->connection; i++)
	{
		DBusMessage *message = dbus_connection_pop_message(a->connection);
		if (!message)
			break;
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
	if (a->buffered)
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
