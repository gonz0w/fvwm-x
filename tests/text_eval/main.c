/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"
#include "text_eval.h"
#include "libs/font_text.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#ifndef TEXT_BACKEND
#define TEXT_BACKEND "scalar"
#endif

static double seconds(clockid_t clock)
{
	struct timespec now;
	if (clock_gettime(clock, &now) != 0)
		exit(2);
	return now.tv_sec + now.tv_nsec / 1e9;
}

static long number(const char *value, long low, long high)
{
	char *end;
	long result;
	errno = 0;
	result = strtol(value, &end, 10);
	if (errno || !*value || *end || result < low || result > high)
	{
		fprintf(stderr, "invalid bounded integer: %s\n", value);
		exit(2);
	}
	return result;
}

static int hex_digit(unsigned char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static size_t load_cases(const char *path, struct text_case *cases)
{
	FILE *file = fopen(path, "r");
	char line[TEXT_LIMIT * 2 + 256];
	size_t count = 0;

	if (!file) { perror(path); exit(2); }
	while (fgets(line, sizeof(line), file))
	{
		char *field[7], *save = NULL, *part;
		size_t fields = 0, unit, repeat;
		struct text_case *item;
		if (line[0] == '#' || line[0] == '\n') continue;
		if (!strchr(line, '\n') || count == CASE_LIMIT) goto invalid;
		for (part = strtok_r(line, "\t\r\n", &save); part;
		     part = strtok_r(NULL, "\t\r\n", &save))
		{
			if (fields == 7) goto invalid;
			field[fields++] = part;
		}
		if (fields != 7) goto invalid;
		item = &cases[count++];
		if (strlen(field[0]) >= sizeof(item->id)) goto invalid;
		for (const char *p = field[0]; *p; p++)
			if (!((*p >= 'a' && *p <= 'z') || *p == '-' ||
			    (*p >= '0' && *p <= '9'))) goto invalid;
		strcpy(item->id, field[0]);
		unit = strlen(field[1]);
		if (!unit || unit % 2) goto invalid;
		unit /= 2;
		repeat = (size_t)number(field[2], 1, TEXT_LIMIT);
		if (unit > TEXT_LIMIT / repeat) goto invalid;
		for (size_t i = 0; i < unit; i++)
		{
			int hi = hex_digit(field[1][2 * i]);
			int lo = hex_digit(field[1][2 * i + 1]);
			if (hi < 0 || lo < 0 || (hi == 0 && lo == 0))
				goto invalid;
			item->text[i] = (unsigned char)((hi << 4) | lo);
		}
		for (size_t i = 1; i < repeat; i++)
			memcpy(item->text + unit * i, item->text, unit);
		item->bytes = unit * repeat;
		item->expected_scalars = (int)number(field[3], 0, TEXT_LIMIT);
		item->expected_graphemes = (int)number(field[4], -1, TEXT_LIMIT);
		item->valid = (int)number(field[5], 0, 1);
		if (item->expected_graphemes >= 0)
		{
			int n = 0;
			for (part = strtok_r(field[6], ",", &save); part;
			     part = strtok_r(NULL, ",", &save))
			{
				if (n > item->expected_graphemes) goto invalid;
				item->expected_offsets[n++] =
				    (size_t)number(part, 0, (long)item->bytes);
			}
			if (n != item->expected_graphemes + 1 ||
			    item->expected_offsets[0] != 0 ||
			    item->expected_offsets[n - 1] != item->bytes)
				goto invalid;
			for (int i = 1; i < n; i++)
				if (item->expected_offsets[i] <=
				    item->expected_offsets[i - 1]) goto invalid;
		}
		for (size_t i = 0; i < item->bytes;)
		{
			item->offsets[item->scalars] = i;
			i += font_text_utf8(item->text + i, item->bytes - i,
			    &item->codepoints[item->scalars++]);
		}
		item->offsets[item->scalars] = item->bytes;
		if (item->scalars != (size_t)item->expected_scalars)
			goto invalid;
	}
	if (ferror(file) || !count) goto invalid;
	fclose(file);
	return count;
invalid:
	fprintf(stderr, "invalid workload near case %zu\n", count);
	fclose(file);
	exit(2);
}

int text_boundary_matches(const struct text_case *input, int index,
	size_t offset)
{
	return index >= 0 && index <= input->expected_graphemes &&
	    input->expected_offsets[index] == offset;
}

void text_result_init(struct text_result *result)
{
	*result = (struct text_result){
		.graphemes = -1, .carets = -1, .glyphs = -1,
		.missing = -1, .fallbacks = -1, .wrap_lines = -1,
		.ellipsized = -1, .hit_byte = -1, .hit_trailing = -1,
		.normalized_bytes = -1, .folded_bytes = -1,
		.word_segments = -1, .line_segments = -1, .normalization_ok = -1,
		.edit_backspace_byte = -1, .boundary_ok = -1, .width = -1
	};
}

static void integer(const char *key, int value)
{
	printf(",\"%s\":", key);
	if (value < 0) printf("null"); else printf("%d", value);
}

static void json_string(const char *text)
{
	putchar('"');
	for (const unsigned char *p = (const unsigned char *)text; *p; p++)
	{
		if (*p == '"' || *p == '\\') putchar('\\');
		if (*p < 32) printf("\\u%04x", *p); else putchar(*p);
	}
	putchar('"');
}

/* Linux records the actually mapped closure, including late font libraries.
 * This is not the package/install closure. Other OSes use external tooling. */
static void loaded_objects(void)
{
	printf(",\"loaded_objects\":");
#ifdef __linux__
	FILE *file = fopen("/proc/self/maps", "r");
	char line[4096], seen[128][1024];
	size_t count = 0;
	int truncated = 0;
	if (!file) { printf("null"); return; }
	printf("[");
	while (fgets(line, sizeof(line), file))
	{
		char *path = strchr(line, '/');
		int duplicate = 0;
		if (!path) continue;
		path[strcspn(path, "\n")] = 0;
		if (strlen(path) >= sizeof(seen[0]) || count == 128)
		{
			truncated = 1;
			continue;
		}
		for (size_t i = 0; i < count; i++)
			if (!strcmp(path, seen[i])) duplicate = 1;
		if (duplicate) continue;
		if (count) printf(",");
		strcpy(seen[count++], path);
		json_string(path);
	}
	fclose(file);
	printf("],\"loaded_objects_truncated\":%s", truncated ? "true" : "false");
#else
	printf("null");
#endif
}

int main(int argc, char **argv)
{
	static struct text_case cases[CASE_LIMIT];
	struct text_result results[CASE_LIMIT];
	struct text_options options = {TEXT_BACKEND, "DejaVu Sans", 12, 160};
	const char *workload = "tests/text_eval/workload.tsv";
	int iterations = 100, failures = 0;
	size_t count;
	double start = seconds(CLOCK_MONOTONIC), setup, wall, cpu;
	struct rusage usage;

	for (int i = 1; i < argc; i++)
	{
		if (i + 1 == argc) goto help;
		if (!strcmp(argv[i], "--backend")) options.backend = argv[++i];
		else if (!strcmp(argv[i], "--workload")) workload = argv[++i];
		else if (!strcmp(argv[i], "--font")) options.font = argv[++i];
		else if (!strcmp(argv[i], "--iterations"))
			iterations = (int)number(argv[++i], 1, 100000);
		else if (!strcmp(argv[i], "--size"))
			options.size = number(argv[++i], 1, 256);
		else if (!strcmp(argv[i], "--width"))
			options.width = (int)number(argv[++i], 1, 32767);
		else goto help;
	}
	if (strcmp(options.backend, TEXT_BACKEND)) goto help;
	count = load_cases(workload, cases);
	if (!text_backend_open(&options))
	{
		fprintf(stderr, "%s initialization unavailable\n", TEXT_BACKEND);
		text_backend_close();
		return 77;
	}
	setup = seconds(CLOCK_MONOTONIC) - start;
	wall = seconds(CLOCK_MONOTONIC);
	cpu = seconds(CLOCK_PROCESS_CPUTIME_ID);
	for (int repeat = 0; repeat < iterations; repeat++)
		for (size_t i = 0; i < count; i++)
		{
			text_result_init(&results[i]);
			if (!text_backend_run(&cases[i], &results[i]))
			{
				fprintf(stderr, "backend failed: %s\n", cases[i].id);
				text_backend_close();
				return 1;
			}
		}
	cpu = seconds(CLOCK_PROCESS_CPUTIME_ID) - cpu;
	wall = seconds(CLOCK_MONOTONIC) - wall;
	for (size_t i = 0; i < count; i++)
	{
		struct text_result *r = &results[i];
		if (r->boundary_ok == 0) failures++;
		if (r->normalization_ok == 0) failures++;
		printf("{\"type\":\"case\",\"backend\":\"%s\",\"id\":\"%s\","
		    "\"bytes\":%zu,\"scalars\":%zu,\"valid_utf8\":%s",
		    TEXT_BACKEND, cases[i].id, cases[i].bytes, cases[i].scalars,
		    cases[i].valid ? "true" : "false");
#define OUT(member) integer(#member, r->member)
		OUT(graphemes); OUT(carets); OUT(glyphs); OUT(missing);
		OUT(fallbacks); OUT(wrap_lines); OUT(ellipsized);
		OUT(hit_byte); OUT(hit_trailing); OUT(normalized_bytes);
		OUT(folded_bytes); OUT(word_segments); OUT(line_segments);
		OUT(normalization_ok);
		OUT(edit_backspace_byte); OUT(boundary_ok);
#undef OUT
		printf(",\"width_px\":");
		if (r->width < 0) printf("null"); else printf("%.6f", r->width);
		printf(",\"font_files\":");
		if (r->fonts[0]) json_string(r->fonts); else printf("null");
		printf("}\n");
	}
	if (getrusage(RUSAGE_SELF, &usage) != 0) return 2;
	printf("{\"type\":\"summary\",\"backend\":\"%s\",\"version\":",
	    TEXT_BACKEND);
	json_string(text_backend_version());
	printf(",\"font\":"); json_string(options.font);
	printf(",\"size_px\":%.0f,\"wrap_width_px\":%d,\"iterations\":%d,"
		    "\"cases\":%zu,\"correctness_failures\":%d,\"setup_wall_s\":%.9f,"
	    "\"run_wall_s\":%.9f,\"run_cpu_s\":%.9f,\"peak_rss_bytes\":%ld",
	    options.size, options.width, iterations, count, failures,
	    setup, wall, cpu,
#ifdef __APPLE__
	    usage.ru_maxrss
#else
	    usage.ru_maxrss * 1024L
#endif
	);
	loaded_objects();
	printf("}\n");
	text_backend_close();
	return failures ? 1 : 0;
help:
	fprintf(stderr, "usage: %s [--backend %s] [--workload PATH] "
	    "[--iterations 1..100000] [--font NAME] [--size 1..256] "
	    "[--width 1..32767]\n", argv[0], TEXT_BACKEND);
	return 2;
}
