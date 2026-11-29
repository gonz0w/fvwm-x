/* This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License; either version 2,
 * or (at your option) any later version.
 */

#include "config.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MEASURE_ARGUMENTS 64
#define MEASURE_ARGUMENT_BYTES 4096U
#define MEASURE_OUTPUT_BYTES 4096U

static double measure_timeval(const struct timeval *value)
{
	return (double)value->tv_sec + (double)value->tv_usec / 1000000.0;
}

static bool measure_rss(long raw, uint64_t *bytes)
{
	uint64_t multiplier = 1024;

	*bytes = 0;
#ifdef __APPLE__
	multiplier = 1;
#endif
	if (raw < 0 || (uint64_t)raw > UINT64_MAX / multiplier)
		return false;
	*bytes = (uint64_t)raw * multiplier;
	return true;
}

static bool measure_write(int descriptor, const char *text, size_t bytes)
{
	while (bytes != 0)
	{
		ssize_t written = write(descriptor, text, bytes);

		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
			return false;
		text += written;
		bytes -= (size_t)written;
	}
	return true;
}

int main(int argc, char **argv)
{
	struct timespec start = {0}, end = {0};
	struct rusage child_usage = {0}, parent_usage = {0};
	struct stat attributes;
	char output[MEASURE_OUTPUT_BYTES];
	char wall_text[64], user_text[64], system_text[64];
	char child_rss_text[64], parent_rss_text[64];
	char exit_text[32], signal_text[32];
	size_t argument_bytes = 0;
	uint64_t child_rss = 0, parent_rss = 0;
	bool wall_valid, child_valid, parent_valid;
	bool child_rss_valid, parent_rss_valid;
	int descriptor, status = 0, target_result, bytes;
	pid_t child, waited;

	if (argc < 5 || argc > MEASURE_ARGUMENTS ||
	    strcmp(argv[1], "--metrics") != 0 ||
	    strcmp(argv[3], "--") != 0 || argv[2][0] == '\0' ||
	    argv[4][0] == '\0')
		goto usage;
	/* Bound the combined argument text, including separators represented
	 * by terminating NULs. No argument string is copied or shell-expanded. */
	for (int i = 1; i < argc; i++)
	{
		size_t length = strnlen(argv[i], MEASURE_ARGUMENT_BYTES + 1);

		if (length >= MEASURE_ARGUMENT_BYTES ||
		    length + 1 > MEASURE_ARGUMENT_BYTES - argument_bytes)
			goto usage;
		argument_bytes += length + 1;
	}
	descriptor = open(argv[2], O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC |
		O_NOFOLLOW | O_NONBLOCK, 0600);
	if (descriptor < 0)
	{
		perror("measure: create metrics");
		return 2;
	}
	if (fstat(descriptor, &attributes) != 0 || !S_ISREG(attributes.st_mode))
	{
		fprintf(stderr, "measure: metrics must be a new regular file\n");
		close(descriptor);
		return 2;
	}
	if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
	{
		perror("measure: start clock");
		close(descriptor);
		return 2;
	}
	/* Fork only after exec of this small launcher. Neither child changes its
	 * process group: the outer harness retains its deadline/teardown authority.
	 * The launcher's own peak can carry an inherited floor; report it rather
	 * than inferring the child measurement's quality before a native control. */
	child = fork();
	if (child < 0)
	{
		perror("measure: fork");
		close(descriptor);
		return 2;
	}
	if (child == 0)
	{
		execvp(argv[4], &argv[4]);
		perror("measure: exec target");
		_exit(127);
	}
	do
	{
		waited = waitpid(child, &status, 0);
	} while (waited < 0 && errno == EINTR);
	if (waited != child)
	{
		perror("measure: waitpid");
		close(descriptor);
		return 2;
	}
	wall_valid = clock_gettime(CLOCK_MONOTONIC, &end) == 0;
	/* This fresh launcher creates exactly one child. RUSAGE_CHILDREN after
	 * waitpid is the portable equivalent needed here; no prior children can
	 * contaminate it. It includes any reaped descendants as the OS reports. */
	child_valid = getrusage(RUSAGE_CHILDREN, &child_usage) == 0;
	parent_valid = getrusage(RUSAGE_SELF, &parent_usage) == 0;
	child_rss_valid = child_valid && measure_rss(child_usage.ru_maxrss,
		&child_rss);
	parent_rss_valid = parent_valid && measure_rss(parent_usage.ru_maxrss,
		&parent_rss);
	strcpy(wall_text, "null");
	strcpy(user_text, "null");
	strcpy(system_text, "null");
	strcpy(child_rss_text, "null");
	strcpy(parent_rss_text, "null");
	strcpy(exit_text, "null");
	strcpy(signal_text, "null");
	if (wall_valid)
		snprintf(wall_text, sizeof(wall_text), "%.9f",
			(double)(end.tv_sec - start.tv_sec) +
			(double)(end.tv_nsec - start.tv_nsec) / 1000000000.0);
	if (child_valid)
	{
		snprintf(user_text, sizeof(user_text), "%.9f",
			measure_timeval(&child_usage.ru_utime));
		snprintf(system_text, sizeof(system_text), "%.9f",
			measure_timeval(&child_usage.ru_stime));
	}
	if (child_rss_valid)
		snprintf(child_rss_text, sizeof(child_rss_text), "%" PRIu64, child_rss);
	if (parent_rss_valid)
		snprintf(parent_rss_text, sizeof(parent_rss_text), "%" PRIu64, parent_rss);
	if (WIFEXITED(status))
	{
		target_result = WEXITSTATUS(status);
		snprintf(exit_text, sizeof(exit_text), "%d", target_result);
	}
	else if (WIFSIGNALED(status))
	{
		target_result = 128 + WTERMSIG(status);
		snprintf(signal_text, sizeof(signal_text), "%d", WTERMSIG(status));
	}
	else
		target_result = 2;
	bytes = snprintf(output, sizeof(output),
		"{\"scope\":\"whole_child_process\",\"measurement_complete\":%s,"
		"\"wall_s\":%s,\"user_s\":%s,\"system_s\":%s,"
		"\"peak_rss_bytes\":%s,\"ru_maxrss_raw\":%ld,"
		"\"ru_maxrss_unit\":\"%s\",\"child_usage_available\":%s,"
		"\"exit_status\":%s,\"signal\":%s,\"wait_status_raw\":%d,"
		"\"parent_current_rss_bytes\":null,\"parent_peak_rss_bytes\":%s,"
		"\"parent_ru_maxrss_raw\":%ld,\"parent_usage_available\":%s,"
		"\"parent_peak_may_include_inherited_floor\":true,"
		"\"startup_only_s\":null,\"idle_wakeups\":null,\"allocations\":null}\n",
		wall_valid && child_valid && child_rss_valid ? "true" : "false",
		wall_text, user_text, system_text, child_rss_text,
		child_usage.ru_maxrss,
#ifdef __APPLE__
		"bytes",
#else
		"KiB",
#endif
		child_valid ? "true" : "false", exit_text, signal_text, status,
		parent_rss_text, parent_usage.ru_maxrss,
		parent_valid ? "true" : "false");
	if (bytes < 0 || (size_t)bytes >= sizeof(output) ||
	    !measure_write(descriptor, output, (size_t)bytes))
		fprintf(stderr, "measure: metrics write failed\n");
	if (close(descriptor) != 0)
		perror("measure: close metrics");
	/* Preserve the target's status even if measurement/reporting failed.
	 * Consumers must require measurement_complete and a complete metrics file. */
	return target_result;
usage:
	fprintf(stderr, "usage: measure --metrics NEWJSON -- BINARY [args]\n");
	return 2;
}
