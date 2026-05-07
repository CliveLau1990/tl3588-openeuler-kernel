// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#include "helper-common.h"

int cmd_timer(int argc, char **argv)
{
	long period_us, count, tolerance_pct;
	const char *mode;
	struct itimerspec spec;
	uint64_t expirations, total = 0;
	long long start, end, expected, actual, diff;
	int fd;

	if (argc != 5) {
		fprintf(stderr, "usage: timer PERIOD_US COUNT MODE TOLERANCE_PCT\n");
		return TEST_USAGE;
	}

	period_us = parse_long(argv[1], 1, 3600000000L, "period_us");
	count = parse_long(argv[2], 1, 100000000, "count");
	mode = argv[3];
	tolerance_pct = parse_long(argv[4], 0, 1000, "tolerance_pct");
	fd = timerfd_create(CLOCK_MONOTONIC, 0);
	if (fd < 0) {
		say("SKIP", "timerfd unavailable: %s", strerror(errno));
		return TEST_SKIP;
	}
	memset(&spec, 0, sizeof(spec));
	spec.it_value.tv_sec = period_us / 1000000;
	spec.it_value.tv_nsec = (period_us % 1000000) * 1000;
	if (!strcmp(mode, "periodic")) {
		spec.it_interval = spec.it_value;
	} else if (strcmp(mode, "oneshot")) {
		close(fd);
		say("FAIL", "unknown timer mode %s", mode);
		return TEST_FAIL;
	}
	start = monotonic_us();
	if (timerfd_settime(fd, 0, &spec, NULL) < 0) {
		close(fd);
		say("FAIL", "timerfd_settime: %s", strerror(errno));
		return TEST_FAIL;
	}
	while (total < (uint64_t)count) {
		if (read(fd, &expirations, sizeof(expirations)) != sizeof(expirations)) {
			close(fd);
			say("FAIL", "timerfd read: %s", strerror(errno));
			return TEST_FAIL;
		}
		total += expirations;
		if (!strcmp(mode, "oneshot"))
			break;
	}
	end = monotonic_us();
	close(fd);

	expected = !strcmp(mode, "oneshot") ? period_us : period_us * count;
	actual = end - start;
	diff = actual > expected ? actual - expected : expected - actual;
	if (diff * 100 > expected * tolerance_pct) {
		say("FAIL", "timer %s period=%ldus count=%ld actual=%lldus expected=%lldus",
		    mode, period_us, count, actual, expected);
		return TEST_FAIL;
	}
	say("PASS", "timer %s period=%ldus count=%llu actual=%lldus",
	    mode, period_us, (unsigned long long)total, actual);
	return TEST_PASS;
}
