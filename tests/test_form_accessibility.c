/* This program is free software; you can redistribute it and/or modify it
 * under the GNU General Public License, version 2 or any later version. */
#include "config.h"
#include "modules/FvwmForm/form_accessibility.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void text_ranges(void)
{
	const char text[] = "A\xc3\xa9\xf0\x9f\x98\x80";
	const char *invalid[] = {"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80",
		"\xf0\x9f", "\x80", "\x1b", "\x7f", "\xc2\x85"};
	size_t first = 99, bytes = 99;
	int count = -1;

	assert(form_accessibility_text(text, sizeof(text) - 1, &count));
	assert(count == 3);
	assert(form_accessibility_range(text, 1, 2, &first, &bytes));
	assert(first == 1 && bytes == 2);
	assert(form_accessibility_range(text, 2, -1, &first, &bytes));
	assert(first == 3 && bytes == 4);
	assert(form_accessibility_range(text, 3, 3, &first, &bytes));
	assert(first == 7 && bytes == 0);
	assert(form_accessibility_range(text, 0, 0, &first, &bytes));
	assert(first == 0 && bytes == 0);
	assert(!form_accessibility_range(text, -1, 1, &first, &bytes));
	assert(first == 0 && bytes == 0);
	assert(!form_accessibility_range(text, 2, 1, &first, &bytes));
	assert(!form_accessibility_range(text, 0, 4, &first, &bytes));
	assert(!form_accessibility_range(text, 0, -2, &first, &bytes));
	assert(!form_accessibility_range(text, INT_MAX, -1, &first, &bytes));
	assert(!form_accessibility_range(text, 0, 1, NULL, &bytes));
	assert(form_accessibility_text("\xef\xbf\xbd", 3, &count) && count == 1);
	assert(form_accessibility_text("line\n\t", 6, &count) && count == 6);
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
	{
		count = 77;
		assert(!form_accessibility_text(invalid[i], 32, &count));
		assert(count == 0);
	}
	char maximum[FORM_ACCESSIBILITY_TEXT_MAX + 2];
	memset(maximum, 'a', sizeof(maximum));
	maximum[FORM_ACCESSIBILITY_TEXT_MAX] = '\0';
	assert(form_accessibility_text(maximum, FORM_ACCESSIBILITY_TEXT_MAX, &count));
	assert(count == FORM_ACCESSIBILITY_TEXT_MAX);
	maximum[FORM_ACCESSIBILITY_TEXT_MAX] = 'a';
	maximum[FORM_ACCESSIBILITY_TEXT_MAX + 1] = '\0';
	assert(!form_accessibility_text(maximum, FORM_ACCESSIBILITY_TEXT_MAX, &count));
}

static void paths(void)
{
	uint32_t id;
	const char *invalid[] = {"", "/org/a11y/atspi/accessible/n0",
		"/org/a11y/atspi/accessible/n01", "/org/a11y/atspi/accessible/n-1",
		"/org/a11y/atspi/accessible/n4294967296",
		"/org/a11y/atspi/accessible/n9999999999999999999",
		"/org/a11y/atspi/accessible/n1/tail", FORM_ACCESSIBILITY_ROOT "x"};
	assert(form_accessibility_path(FORM_ACCESSIBILITY_ROOT, &id) && id == 0);
	assert(form_accessibility_path("/org/a11y/atspi/accessible/n4294967295", &id));
	assert(id == UINT32_MAX);
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
	{
		id = 99;
		assert(!form_accessibility_path(invalid[i], &id));
		assert(id == 0);
	}
	assert(!form_accessibility_path(NULL, &id));
	assert(!form_accessibility_path(FORM_ACCESSIBILITY_ROOT, NULL));
}

static void trees(void)
{
	form_accessibility_node tree[] = {
		{.id = 0, .parent = 0, .role = FORM_A11Y_APPLICATION, .name = "Form"},
		{.id = 4, .parent = 0, .role = FORM_A11Y_DIALOG, .name = "Settings"},
		{.id = 8, .parent = 4, .role = FORM_A11Y_TEXT, .name = "Query",
		 .text = "\xc3\xa9", .caret = 1, .focus = true, .set_caret = true},
		{.id = 9, .parent = 4, .role = FORM_A11Y_BUTTON, .name = "Apply",
		 .activate = true},
	};
	assert(form_accessibility_nodes(tree, 4));
	assert(form_accessibility_nodes(NULL, 0));
	assert(!form_accessibility_nodes(NULL, 1));
	assert(!form_accessibility_nodes(tree, FORM_ACCESSIBILITY_MAX + 1));
	tree[2].caret = 2; /* Count characters, never UTF-8 bytes. */
	assert(!form_accessibility_nodes(tree, 4));
	tree[2].caret = 1;
	tree[2].parent = 9; /* Parent must already exist, forbidding cycles. */
	assert(!form_accessibility_nodes(tree, 4));
	tree[2].parent = 4;
	tree[3].id = 8;
	assert(!form_accessibility_nodes(tree, 4));
	tree[3].id = 9;
	tree[3].width = -1;
	assert(!form_accessibility_nodes(tree, 4));
	tree[3].width = 0;
	tree[0].role = FORM_A11Y_DIALOG;
	assert(!form_accessibility_nodes(tree, 4));
	tree[0].role = FORM_A11Y_APPLICATION;
	tree[2].text = NULL;
	assert(!form_accessibility_nodes(tree, 4));
	tree[2].set_caret = false;
	assert(form_accessibility_nodes(tree, 4));
}

int main(void)
{
	text_ranges();
	paths();
	trees();
#ifndef FORM_ACCESSIBILITY_DBUS
	assert(form_accessibility_new(NULL, NULL, NULL) == NULL);
	assert(form_accessibility_fd(NULL) == -1);
	assert(form_accessibility_events(NULL) == 0);
	assert(form_accessibility_timeout(NULL) == -1);
	assert(form_accessibility_state(NULL) == FORM_A11Y_DISABLED);
	form_accessibility_service(NULL);
	form_accessibility_destroy(NULL);
#endif
	puts("Form accessibility admission: passed");
	return 0;
}
