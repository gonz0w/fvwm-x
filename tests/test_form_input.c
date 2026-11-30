/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include "config.h"
#include "modules/FvwmForm/form_input.h"
#include "libs/defaults.h"
#include "libs/Module.h"
#include "libs/safemalloc.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static size_t allocated_copy_size;

/* Observe helper allocation requests without an allocator-specific size API. */
void *fxmalloc(size_t size)
{
	void *copy = malloc(size);

	assert(copy != NULL);
	allocated_copy_size = size;
	return copy;
}

static void test_packet_views(void)
{
	const unsigned long types[] = {M_CONFIG_INFO, M_STRING, M_ERROR};

	for (size_t words = 0; words <= FvwmPacketBodyMaxSize; words++)
	{
		unsigned long *body = words ? malloc(words * sizeof(*body)) : NULL;

		assert(words == 0 || body != NULL);
		if (body != NULL)
		{
			memset(body, 'x', words * sizeof(*body));
		}
		for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
		{
			assert(!form_packet_is_valid(types[i], body, words));
		}
		if (words > 3)
		{
			((char *)body)[words * sizeof(*body) - 1] = '\0';
			for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
			{
				assert(form_packet_is_valid(types[i], body, words));
			}
		}
		assert(form_packet_is_valid(MX_PROPERTY_CHANGE, body, words) ==
			(words >= 3));
		free(body);
	}
	assert(form_packet_is_valid(0, NULL, 0));
	assert(!form_packet_is_valid(M_ERROR, NULL, 4));
	assert(!form_packet_is_valid(0, NULL, FvwmPacketBodyMaxSize + 1));
}

static void test_text_ownership(void)
{
	const char *quoted[][2] = {
		{"", ""}, {"trailing\\", "trailing\\"},
		{"a\\\"b\" remainder", "a\"b"},
		{"one\\ two\nrest", "one two"},
	};
	const char *tokens[][2] = {
		{"", ""}, {"trailing\\", "trailing\\"},
		{"one\\ two rest", "one\\ two"}, {"one\trest", "one"},
	};

	for (size_t i = 0; i < sizeof(quoted) / sizeof(quoted[0]); i++)
	{
		char *copy = form_copy_quoted(quoted[i][0]);
		assert(strcmp(copy, quoted[i][1]) == 0);
		free(copy);
	}
	for (size_t i = 0; i < sizeof(tokens) / sizeof(tokens[0]); i++)
	{
		char *copy = form_copy_token(tokens[i][0]);
		assert(strcmp(copy, tokens[i][1]) == 0);
		free(copy);
	}
	char blank[] = "", newline[] = "\n", line[] = "text\n";
	assert(!form_chomp_line(blank) && !form_chomp_line(newline));
	assert(form_chomp_line(line) && strcmp(line, "text") == 0);
}

static void test_timeout_preparation(void)
{
	form_timeout_args args;
	const char *bad[] = {"", "20", "20 Nop", "20 \"Nop", "20 Nop \"text"};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		memset(&args, 0xff, sizeof(args));
		assert(!form_parse_timeout(bad[i], &args));
		assert(args.command == NULL && args.text == NULL && args.ticks == 0);
	}
	assert(form_parse_timeout("20 \"Nop \\\"quoted\\\"\" \"Remaining %%\"", &args));
	assert(args.ticks == 20 && args.quoted_command && args.quoted_text);
	char *command = form_copy_quoted(args.command);
	char *text = form_copy_quoted(args.text);
	assert(strcmp(command, "Nop \"quoted\"") == 0);
	assert(strcmp(text, "Remaining %%") == 0);
	free(command);
	free(text);
	assert(form_parse_timeout("999999999999999999999 Nop text", &args));
	assert(args.ticks == 99999 && !args.quoted_command && !args.quoted_text);
	assert(form_parse_timeout("-999999999999999999999 Nop \"\"", &args));
	assert(args.ticks == 0);
	assert(form_parse_timeout("12tail Nop \"text\"", &args));
	assert(args.ticks == 12 && args.command_length == 3);
	assert(form_parse_timeout("other Nop \"text\"", &args));
	assert(args.ticks == 0);
}

static void test_button_preparation(void)
{
	form_button_args args;
	const char *bad[] = {"", " \t", "continue \"", "quit \"unfinished\\"};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		memset(&args, 0xff, sizeof(args));
		assert(!form_parse_button(bad[i], &args));
		assert(args.mode == NULL && args.text == NULL && args.key == NULL);
	}
	assert(form_parse_button("continue \"Say \\\"hello\\\"\" F12", &args));
	assert(args.quoted_text && strcmp(args.key, "F12") == 0);
	char *copy = form_copy_quoted(args.text);
	assert(strcmp(copy, "Say \"hello\"") == 0);
	free(copy);
	assert(form_parse_button("restart \"\" ^M", &args));
	assert(args.quoted_text && strcmp(args.key, "^M") == 0);
	assert(form_parse_button("continue", &args));
	assert(!args.quoted_text && *args.key == '\0');
	assert(form_parse_button("continue F1", &args));
	assert(!args.quoted_text && strcmp(args.key, "F1") == 0);
}

static void test_button_alt_shortcuts(void)
{
	const char *bad[] = {
		"", "A", "Al", "Alt", "Alt-", "Alt-aa", "Alt-F extra",
		"Alt-F;", "Alt- F", "Alt-_", "Alt-!", "Alt-\xc3\xa9",
		" Alt-F", "Alt-F1", "^F", "F1", "Meta-F", "Alt--"
	};
	form_button_args args;
	int key;

	assert(form_parse_button("continue \"Filter (Alt-F)\" Alt-F", &args));
	assert(form_button_alt_key(args.key, &key));
	assert(key == FORM_BUTTON_ALT_BASE + 'f');
	assert(form_parse_button("continue Alt-1", &args));
	assert(!args.quoted_text && form_button_alt_key(args.key, &key));
	assert(key == FORM_BUTTON_ALT_BASE + '1');
	assert(form_button_alt_key("aLt-Z \t", &key));
	assert(key == FORM_BUTTON_ALT_BASE + 'z');
	for (unsigned long c = 0; c < 256; c++)
	{
		bool valid = (c >= 'a' && c <= 'z') ||
			(c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
		unsigned long normalized = c >= 'A' && c <= 'Z' ?
			c + 'a' - 'A' : c;
		char token[] = "Alt-X";

		assert(form_button_alt_code(c) == (valid ?
			FORM_BUTTON_ALT_BASE + (int)normalized : -1));
		if (valid)
		{
			token[4] = c;
			assert(form_button_alt_key(token, &key));
			assert(key == form_button_alt_code(c) && key > 291);
		}
	}
	assert(form_button_alt_code(ULONG_MAX) == -1);
	assert(form_button_alt_code(0x1000066) == -1);
	assert(!form_button_alt_key(NULL, &key) && key == -1);
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		key = 1234;
		assert(!form_button_alt_key(bad[i], &key) && key == -1);
	}
}

static void test_argument_cursor(void)
{
	const char empty[] = "", final[] = "10", trailing[] = "10 \t\n";
	const char fields[] = "10\t\"initial text\"";

	assert(form_next_argument(empty) == empty);
	assert(form_next_argument(final) == final + 2);
	assert(form_next_argument(trailing) == trailing + strlen(trailing));
	assert(strcmp(form_next_argument(fields), "\"initial text\"") == 0);
}

static void test_copy_excludes_following_fields(void)
{
	char input[2048];

	memset(input, 'x', sizeof(input));
	memcpy(input, "short\"", 6);
	input[sizeof(input) - 1] = '\0';
	char *copy = form_copy_quoted(input);
	assert(strcmp(copy, "short") == 0 && allocated_copy_size == 6);
	free(copy);
	input[5] = ' ';
	copy = form_copy_token(input);
	assert(strcmp(copy, "short") == 0 && allocated_copy_size == 6);
	free(copy);
	copy = form_copy_token("one\\ two rest");
	assert(strcmp(copy, "one\\ two") == 0 && allocated_copy_size == 9);
	free(copy);
	copy = form_copy_quoted("one\\\"two\" rest");
	assert(strcmp(copy, "one\"two") == 0 && allocated_copy_size == 9);
	free(copy);
}

static void test_data_preparation(void)
{
	form_data_args args;
	const char *bad[] = {"", " \n", "file", "file \t"};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		memset(&args, 0xff, sizeof(args));
		assert(!form_parse_data(bad[i], &args));
		assert(args.filename == NULL && args.prefix == NULL);
	}
	assert(form_parse_data("file\\ name\tData_ remaining", &args));
	char *filename = form_copy_token(args.filename);
	char *prefix = form_copy_token(args.prefix);
	assert(strcmp(filename, "file\\ name") == 0);
	assert(strcmp(prefix, "Data_") == 0);
	free(filename);
	free(prefix);
}

static void test_array_capacity(void)
{
	int capacity, current = 0, growths = 0;

	for (int used = 0; used < 256; used++)
	{
		assert(form_array_capacity(current, used, 1, 8,
			sizeof(char *), &capacity));
		assert(capacity > used);
		growths += current != capacity;
		current = capacity;
	}
	assert(growths == 6 && current == 256);
	assert(form_array_capacity(32, 30, 2, 32, sizeof(char *), &capacity));
	assert(capacity == 32);
	assert(form_array_capacity(32, 31, 2, 32, sizeof(char *), &capacity));
	assert(capacity == 64);
	assert(form_array_capacity(8, 8, 1, 8, sizeof(char *), &capacity));
	assert(capacity == 16);
	assert(form_array_capacity(INT_MAX - 1, INT_MAX - 1, 1, 8, 1,
		&capacity));
	assert(capacity == INT_MAX);
	assert(!form_array_capacity(INT_MAX, INT_MAX, 1, 8, 1, &capacity));
	assert(capacity == 0);
	assert(!form_array_capacity(-1, 0, 1, 8, 1, &capacity));
	assert(!form_array_capacity(0, -1, 1, 8, 1, &capacity));
	assert(!form_array_capacity(0, 0, 0, 8, 1, &capacity));
	assert(!form_array_capacity(0, 0, 1, 0, 1, &capacity));
	assert(!form_array_capacity(0, 0, 1, 8, 0, &capacity));
	assert(form_array_capacity(0, 0, 1, 8, SIZE_MAX, &capacity));
	assert(capacity == 1);
	assert(!form_array_capacity(0, 1, 1, 8, SIZE_MAX, &capacity));
	assert(capacity == 0);
}

static void test_input_dimensions(void)
{
	int width, x, y;
	form_input_args args;
	const char *bad[] = {"", "field", "field 0", "field -1",
		"field other", "field 999999999999999999999"};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		memset(&args, 0xff, sizeof(args));
		assert(!form_parse_input(bad[i], &args));
		assert(args.name == NULL && args.initial == NULL && args.width == 0);
	}
	assert(form_parse_input("field\\ name 10tail \"initial\"", &args));
	assert(args.width == 10 && strcmp(args.initial, "\"initial\"") == 0);
	char *name = form_copy_token(args.name);
	assert(strcmp(name, "field\\ name") == 0);
	free(name);
	assert(form_parse_input("field 1", &args));
	assert(*args.initial == '\0');
	assert(form_input_width("2147483647", &width) && width == INT_MAX);
	assert(!form_input_width("2147483648", &width) && width == 0);
	assert(form_input_geometry(10, 13, 12, 15, &x, &y));
	assert(x == 77 && y == 28);
	assert(form_input_geometry(65523, 2, 12, 15, &x, &y));
	assert(x == 65535 && y == 17);
	assert(!form_input_geometry(65524, 2, 12, 15, &x, &y));
	assert(x == 0 && y == 0);
	assert(!form_input_geometry(INT_MAX, INT_MAX, 12, 15, &x, &y));
	assert(!form_input_geometry(0, 13, 12, 15, &x, &y));
	assert(!form_input_geometry(1, 0, 12, 15, &x, &y));
	assert(!form_input_geometry(1, 65521, 12, 15, &x, &y));
	assert(form_input_geometry(1, 65520, 12, 15, &x, &y));
	assert(y == 65535);
}

static void test_history_navigation(void)
{
	char *values[50] = {0};
	int position = 99;

	assert(!form_history_position(values, 50, 0, -1, &position));
	assert(position == -1);
	assert(!form_history_position(values, 50, 0, 1, &position));
	assert(!form_history_position(NULL, 50, 0, -1, &position));
	assert(!form_history_position(values, 0, 0, -1, &position));
	assert(!form_history_position(values, 50, -1, -1, &position));
	assert(!form_history_position(values, 50, 51, 1, &position));
	assert(!form_history_position(values, 50, 0, INT_MAX, &position));
	values[0] = "first";
	values[7] = "last";
	assert(form_history_position(values, 50, 8, -1, &position));
	assert(position == 7);
	assert(form_history_position(values, 50, 0, -1, &position));
	assert(position == 7);
	assert(form_history_position(values, 50, 7, 1, &position));
	assert(position == 0);
	for (int i = 0; i < 50; i++)
	{
		values[i] = "filled";
	}
	for (int i = 0; i < 50; i++)
	{
		assert(form_history_position(values, 50, i, -1, &position));
		assert(position == (i ? i - 1 : 49));
		assert(form_history_position(values, 50, i, 1, &position));
		assert(position == (i < 49 ? i + 1 : 0));
	}
	assert(form_history_position(values, 50, 50, -1, &position));
	assert(position == 49);
}

static void test_input_cursor(void)
{
	const struct
	{
		int characters, width, cursor, left;
		int expected_cursor, expected_left, expected_visible;
	} cases[] = {
		/* Home must reveal the beginning of a long editable value. */
		{80, 8, 0, 72, 0, 0, 0},
		{80, 8, 80, 0, 80, 72, 8},
		{80, 8, 79, 72, 79, 72, 7},
		{80, 8, 71, 72, 71, 71, 0},
		{80, 8, 9, 0, 9, 1, 8},
		/* A shorter/empty destination cannot inherit an edit past NUL. */
		{3, 8, 80, 72, 3, 3, 0},
		{0, 8, 80, 72, 0, 0, 0},
		{3, 8, 0, 72, 0, 0, 0},
		{3, 8, 0, 0, 0, 0, 0},
		{3, 8, 3, 0, 3, 0, 3},
		{3, 8, -1, -1, 0, 0, 0},
		{3, 8, 3, -1, 3, 0, 3},
		{INT_MAX, 1, INT_MAX, 0, INT_MAX, INT_MAX - 1, 1},
		{INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MAX, 0},
		{0, 1, INT_MIN, INT_MAX, 0, 0, 0},
		{-1, 8, 1, 1, 0, 0, 0},
		{3, 0, 3, 0, 3, 3, 0},
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		int cursor = cases[i].cursor, left = cases[i].left, visible = -1;

		form_input_cursor(cases[i].characters, cases[i].width,
			&cursor, &left, &visible);
		assert(cursor == cases[i].expected_cursor);
		assert(left == cases[i].expected_left);
		assert(visible == cases[i].expected_visible);
		form_input_cursor(cases[i].characters, cases[i].width,
			&cursor, &left, &visible);
		assert(cursor == cases[i].expected_cursor);
		assert(left == cases[i].expected_left);
		assert(visible == cases[i].expected_visible);
	}
	for (int characters = 0; characters <= 16; characters++)
	{
		for (int width = 1; width <= 8; width++)
		{
			for (int initial = -2; initial <= characters + 2; initial++)
			{
				for (int origin = -2; origin <= characters + 2; origin++)
				{
					int cursor = initial, left = origin, visible;

					form_input_cursor(characters, width, &cursor,
						&left, &visible);
					assert(cursor >= 0 && cursor <= characters);
					assert(left >= 0 && left <= cursor);
					assert(visible == cursor - left);
					assert(visible >= 0 && visible <= width);
					if (initial >= 0 && initial <= characters)
						assert(cursor == initial);
				}
			}
		}
	}
	/* Character positions are independent of complete UTF-8 byte storage. */
	const char value[] = "a\xc3\xa9\xe6\x97\xa5\xf0\x9f\x98\x80";
	int cursor = 4, left = 0, visible = -1;

	assert(strlen(value) == 10);
	form_input_cursor(4, 2, &cursor, &left, &visible);
	assert(cursor == 4 && left == 2 && visible == 2);
	cursor = 0;
	form_input_cursor(4, 2, &cursor, &left, &visible);
	assert(cursor == 0 && left == 0 && visible == 0);
	assert(strlen(value) == 10);
}

static int input_boundary_width(void *context, int characters)
{
	const int *widths = context;

	return widths[characters];
}

static int input_boundary_large(void *context, int characters)
{
	int *calls = context;

	(*calls)++;
	return characters;
}

static void test_input_pointer_boundary(void)
{
	/* Unequal glyph advances distinguish nearest boundaries from cells. */
	int widths[] = {0, 4, 14, 20, 21};
	const struct
	{
		int pointer, available, expected;
	} cases[] = {
		{INT_MIN, 21, 0}, {-1, 21, 0}, {0, 21, 0},
		{1, 21, 0}, {2, 21, 1}, {4, 21, 1},
		{8, 21, 1}, {9, 21, 2}, {14, 21, 2},
		{16, 21, 2}, {17, 21, 3}, {20, 21, 3},
		{21, 21, 4}, {INT_MAX, 21, 4},
		/* A partially visible next glyph has no visible end boundary. */
		{13, 13, 1}, {INT_MAX, 13, 1}, {21, 20, 3},
		{21, 0, 0}, {21, -1, 0},
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		assert(form_input_hit(4, cases[i].pointer, cases[i].available,
			input_boundary_width, widths) == cases[i].expected);
	}
	assert(form_input_hit(0, 3, 20, input_boundary_width, widths) == 0);
	assert(form_input_hit(-1, 3, 20, input_boundary_width, widths) == 0);
	assert(form_input_hit(4, 3, 20, NULL, widths) == 0);
	/* Search work depends logarithmically on the admitted character count. */
	int calls = 0;

	assert(form_input_hit(INT_MAX, INT_MAX - 1, INT_MAX,
		input_boundary_large, &calls) == INT_MAX - 1);
	assert(calls <= 34);
}

static void test_input_insertion_capacity(void)
{
	int capacity, bytes, characters;

	assert(form_input_growth(4, 3, 2, 2, 1,
		&capacity, &bytes, &characters));
	assert(capacity >= 6 && bytes == 5 && characters == 3);
	assert(form_input_growth(32, 0, 0, 1, 1,
		&capacity, &bytes, &characters));
	assert(capacity == 32 && bytes == 1 && characters == 1);
	assert(form_input_growth(INT_MAX, INT_MAX - 2, INT_MAX - 2, 1, 1,
		&capacity, &bytes, &characters));
	assert(capacity == INT_MAX && bytes == INT_MAX - 1);
	assert(!form_input_growth(INT_MAX, INT_MAX - 1, 0, 1, 1,
		&capacity, &bytes, &characters));
	assert(capacity == 0 && bytes == 0 && characters == 0);
	assert(!form_input_growth(4, 3, INT_MAX, 1, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, 3, 2, SIZE_MAX, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, 4, 0, 1, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(0, 0, 0, 1, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, -1, 0, 1, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, 0, -1, 1, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, 0, 0, 0, 1,
		&capacity, &bytes, &characters));
	assert(!form_input_growth(4, 0, 0, 1, 0,
		&capacity, &bytes, &characters));
}


static void test_label_text(void)
{
	assert(form_label_text("\"\""));
	assert(form_label_text("\"escaped \\\" quote\" "));
	assert(!form_label_text("plain"));
	assert(!form_label_text("\"unterminated"));
	assert(!form_label_text("\"ok\" trailing"));
	assert(!form_label_text("\"line\nnext\""));
	char text[1026];
	memset(text, 'x', sizeof(text));
	text[0] = '"'; text[1023] = '"'; text[1024] = '\0';
	assert(form_label_text(text));
	text[1023] = 'x'; text[1024] = '"'; text[1025] = '\0';
	assert(!form_label_text(text));
}

static void test_close_command(void)
{
	char *command = NULL;
	const char literal[] = "SendToModule Owner close $(field)";
	char boundary[MAX_MODULE_INPUT_TEXT_LEN + 2];
	char *previous;

	assert(!form_set_close_command(&command, ""));
	assert(!form_set_close_command(&command, " \t\r\n"));
	assert(command == NULL);
	assert(form_set_close_command(&command, literal));
	assert(strcmp(command, literal) == 0);
	previous = command;
	assert(!form_set_close_command(&command, " \t"));
	assert(command == previous);
	memset(boundary, 'x', sizeof(boundary));
	boundary[MAX_MODULE_INPUT_TEXT_LEN + 1] = '\0';
	assert(!form_set_close_command(&command, boundary));
	assert(command == previous && strcmp(command, literal) == 0);
	boundary[MAX_MODULE_INPUT_TEXT_LEN] = '\0';
	assert(form_set_close_command(&command, boundary));
	assert(strlen(command) == MAX_MODULE_INPUT_TEXT_LEN);
	assert(allocated_copy_size == MAX_MODULE_INPUT_TEXT_LEN + 1);
	assert(form_set_close_command(&command, "!literal $(field)"));
	assert(strcmp(command, "!literal $(field)") == 0);
	free(command);
}

static void test_hex_text(void)
{
	const char *invalid[] = {
		"", "X41", "41", "x0", "xgg", "x41 trailing", "x41 ",
		"x00", "x09", "x0a", "x1f", "x7f", "xc280", "xc29f",
		"x80", "xc0af", "xc2", "xe080af", "xedA080", "xf4908080"
	};
	const char literal[] = "  %\"\\$()& café 日本 😀  ";
	const char digits[] = "0123456789abcdef";
	char hex[2 * FORM_HEX_TEXT_MAX + 4];
	char *copy;

	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
		assert(form_decode_hex_text(invalid[i]) == NULL);
	copy = form_decode_hex_text("x");
	assert(copy != NULL && strcmp(copy, "") == 0);
	free(copy);
	hex[0] = 'x';
	for (size_t i = 0; i < strlen(literal); i++)
	{
		unsigned char byte = (unsigned char)literal[i];

		hex[2 * i + 1] = digits[byte >> 4];
		hex[2 * i + 2] = digits[byte & 15];
	}
	hex[2 * strlen(literal) + 1] = '\0';
	copy = form_decode_hex_text(hex);
	assert(copy != NULL && strcmp(copy, literal) == 0);
	free(copy);
	copy = form_decode_hex_text("xEfBfBd");
	assert(copy != NULL && strcmp(copy, "\xef\xbf\xbd") == 0);
	free(copy);
	for (size_t i = 0; i < FORM_HEX_TEXT_MAX + 1; i++)
	{
		hex[2 * i + 1] = '2';
		hex[2 * i + 2] = '0';
	}
	hex[2 * FORM_HEX_TEXT_MAX + 3] = '\0';
	assert(form_decode_hex_text(hex) == NULL);
	hex[2 * FORM_HEX_TEXT_MAX + 1] = '\0';
	copy = form_decode_hex_text(hex);
	assert(copy != NULL && strlen(copy) == FORM_HEX_TEXT_MAX);
	assert(allocated_copy_size == FORM_HEX_TEXT_MAX + 1);
	free(copy);
}

static void test_utf8_scalar_boundaries(void)
{
	char text[] = "A\xc3\xa9\xe6\x97\xa5\xf0\x9f\x98\x80";
	const size_t offsets[] = {0, 1, 3, 6, 10};
	const int lengths[] = {1, 2, 3, 4, 0};
	char empty[] = "";
	int number, length;

	for (int i = 0; i < 5; i++)
	{
		number = i;
		length = -1;
		assert(find_nth_UTF8_char(text, NULL, &number, &length) ==
			text + offsets[i]);
		assert(number == (i < 4 ? i : 3) && length == lengths[i]);
	}
	number = -1;
	assert(find_nth_UTF8_char(text, NULL, &number, &length) == text + 6);
	assert(number == 3 && length == 4);
	assert(find_nth_UTF8_char(text, NULL, NULL, &length) == text + 6);
	assert(length == 4);
	number = -1;
	assert(find_nth_UTF8_char(empty, NULL, &number, &length) == empty);
	assert(number == -1 && length == 0);
	number = 7;
	assert(find_nth_UTF8_char(empty, NULL, &number, &length) == empty);
	assert(number == -1 && length == 0);
	number = 0;
	assert(find_nth_UTF8_char(NULL, NULL, &number, &length) == NULL);
	assert(number == -1 && length == 0);
	number = 0;
	assert(find_nth_UTF8_char(text, text, &number, &length) == NULL);
	assert(number == -1 && length == 0);

	/* The cut buffer can end within a scalar and need not contain a NUL. */
	char bounded[] = {'A', (char)0xe6, (char)0x97, (char)0xa5};
	for (size_t limit = 1; limit < sizeof(bounded); limit++)
	{
		number = 1;
		assert(find_nth_UTF8_char(bounded, bounded + limit,
			&number, &length) == bounded + 1);
		assert(number == 0 && length == 0);
	}
	number = 1;
	assert(find_nth_UTF8_char(bounded, bounded + sizeof(bounded),
		&number, &length) == bounded + 1);
	assert(number == 1 && length == 3);
	number = 2;
	assert(find_nth_UTF8_char(bounded, bounded + sizeof(bounded),
		&number, &length) == bounded + sizeof(bounded));
	assert(number == 1 && length == 0);
	number = -1;
	assert(find_nth_UTF8_char(bounded, bounded + 2, &number,
		&length) == bounded);
	assert(number == 0 && length == 1);
}

static void test_utf8_scalar_refusal(void)
{
	char *invalid[] = {
		"\x80", "\xc0\xaf", "\xe0\x80\xaf", "\xed\xa0\x80",
		"\xf0\x80\x80\xaf", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80",
		"\xc2", "\xe6\x97", "\xf0\x9f\x98", "\x1f"
	};
	int number, length;

	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
	{
		number = 0;
		assert(find_nth_UTF8_char(invalid[i], NULL, &number,
			&length) == invalid[i]);
		assert(number == -1 && length == 0);
	}
	char valid_prefix[] = "a\xc0\xaf";
	number = -1;
	assert(find_nth_UTF8_char(valid_prefix, NULL, &number,
		&length) == valid_prefix);
	assert(number == 0 && length == 1);
	number = 1;
	assert(find_nth_UTF8_char(valid_prefix, NULL, &number,
		&length) == valid_prefix + 1);
	assert(number == 0 && length == 0);
	char controls[] = "\t\r\n\f\x7f\xc2\x80\xef\xbf\xbd";
	number = -1;
	assert(find_nth_UTF8_char(controls, NULL, &number,
		&length) == controls + 7);
	assert(number == 6 && length == 3);
}

static void test_paste_prefix(void)
{
	const char joining[] = "\xe2\x80\x8d" "x";
	const char barriers[] = {'\t', '\r', '\n', '\016'};
	const char malformed[] = {'a', (char)0xff, 'b'};
	int characters = -1;

	assert(form_input_paste_prefix(joining, sizeof(joining) - 1,
		&characters) == 4 && characters == 2);
	for (size_t i = 0; i < sizeof(barriers); i++)
	{
		char value[] = {'a', barriers[i], 'z'};

		assert(form_input_paste_prefix(value, sizeof(value),
			&characters) == 1 && characters == 1);
		assert(form_input_paste_prefix(value + 1, sizeof(value) - 1,
			&characters) == 0 && characters == 0);
	}
	assert(form_input_paste_prefix("a\fb", 3, &characters) == 3 &&
		characters == 3);
	assert(form_input_paste_prefix(malformed, sizeof(malformed),
		&characters) == 1 && characters == 1);
	assert(form_input_paste_prefix("a\0b", 3, &characters) == 1 &&
		characters == 1);
	assert(form_input_paste_prefix(joining, 2, &characters) == 0 &&
		characters == 0);
	assert(form_input_paste_prefix("", 0, &characters) == 0 && characters == 0);
	assert(form_input_paste_prefix(NULL, 1, &characters) == 0 &&
		characters == 0);
	assert(form_input_paste_prefix("a", (size_t)INT_MAX + 1,
		&characters) == 0 && characters == 0);
	assert(form_input_paste_prefix("a", 1, NULL) == 0);
}

static void test_input_method_selection(void)
{
	assert(!form_input_local_compose(NULL));
	assert(!form_input_local_compose(""));
	assert(!form_input_local_compose("@im="));
	assert(!form_input_local_compose("@im=fcitx"));
	assert(!form_input_local_compose("@im=nonetheless"));
	assert(!form_input_local_compose("@im=Local"));
	assert(!form_input_local_compose("@im=fcitx@im=none"));
	assert(form_input_local_compose("@im=none"));
	assert(form_input_local_compose("@im=local"));
	assert(form_input_local_compose("@other=value@im=none@im=fcitx"));
	assert(form_input_local_compose("@im=local@other=value"));
}

int main(void)
{
	test_input_method_selection();
	test_paste_prefix();
	test_utf8_scalar_boundaries();
	test_utf8_scalar_refusal();
	test_label_text();
	test_close_command();
	test_hex_text();
	char *joined = fxmalloc(5);
	memcpy(joined, "base", 5);
	assert(form_append_text(&joined, " tail", 9));
	assert(strcmp(joined, "base tail") == 0);
	assert(!form_append_text(&joined, " overflow", 9));
	assert(strcmp(joined, "base tail") == 0);
	free(joined);
	test_packet_views();
	test_text_ownership();
	test_timeout_preparation();
	test_button_preparation();
	test_button_alt_shortcuts();
	test_argument_cursor();
	test_copy_excludes_following_fields();
	test_data_preparation();
	test_array_capacity();
	test_input_dimensions();
	test_history_navigation();
	test_input_cursor();
	test_input_pointer_boundary();
	test_input_insertion_capacity();
	assert(form_readiness_timeout(false, false) == -1);
	assert(form_readiness_timeout(false, true) == 100);
	assert(form_readiness_timeout(true, false) == 0);
	assert(form_readiness_timeout(true, true) == 0);
	return 0;
}
