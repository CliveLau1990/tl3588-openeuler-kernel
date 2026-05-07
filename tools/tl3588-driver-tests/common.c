// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "helper-common.h"

void say(const char *status, const char *fmt, ...)
{
	va_list ap;

	printf("%s", status);
	if (fmt && *fmt) {
		printf(": ");
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
	}
	printf("\n");
}

long parse_long(const char *s, long min, long max, const char *name)
{
	char *end = NULL;
	long v;

	errno = 0;
	v = strtol(s, &end, 0);
	if (errno || !end || *end || v < min || v > max) {
		fprintf(stderr, "invalid %s: %s\n", name, s);
		exit(TEST_USAGE);
	}

	return v;
}

int path_exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0;
}

long long monotonic_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

int write_text_file(const char *path, const char *text)
{
	int fd;
	ssize_t len = strlen(text);

	fd = open(path, O_WRONLY);
	if (fd < 0)
		return -errno;
	if (write(fd, text, len) != len) {
		int err = errno;

		close(fd);
		return -err;
	}
	close(fd);
	return 0;
}
