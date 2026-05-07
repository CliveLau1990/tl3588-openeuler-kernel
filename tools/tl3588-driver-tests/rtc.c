// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <linux/rtc.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "helper-common.h"

int cmd_rtc_read_set(int argc, char **argv)
{
	const char *dev;
	long sleep_s;
	struct rtc_time tm_set, tm_read;
	time_t before, after;
	int fd;

	if (argc != 9) {
		fprintf(stderr, "usage: rtc-read-set DEV YEAR MON MDAY HOUR MIN SEC SLEEP_S\n");
		return TEST_USAGE;
	}

	dev = argv[1];
	memset(&tm_set, 0, sizeof(tm_set));
	tm_set.tm_year = parse_long(argv[2], 1970, 2099, "year") - 1900;
	tm_set.tm_mon = parse_long(argv[3], 1, 12, "month") - 1;
	tm_set.tm_mday = parse_long(argv[4], 1, 31, "mday");
	tm_set.tm_hour = parse_long(argv[5], 0, 23, "hour");
	tm_set.tm_min = parse_long(argv[6], 0, 59, "minute");
	tm_set.tm_sec = parse_long(argv[7], 0, 59, "second");
	sleep_s = parse_long(argv[8], 0, 3600, "sleep_s");

	fd = open(dev, O_RDONLY);
	if (fd < 0) {
		say("SKIP", "cannot open %s: %s", dev, strerror(errno));
		return TEST_SKIP;
	}
	if (ioctl(fd, RTC_SET_TIME, &tm_set) < 0) {
		close(fd);
		say("FAIL", "RTC_SET_TIME(%s): %s", dev, strerror(errno));
		return TEST_FAIL;
	}
	before = timegm((struct tm *)&tm_set);
	sleep((unsigned int)sleep_s);
	if (ioctl(fd, RTC_RD_TIME, &tm_read) < 0) {
		close(fd);
		say("FAIL", "RTC_RD_TIME(%s): %s", dev, strerror(errno));
		return TEST_FAIL;
	}
	close(fd);
	after = timegm((struct tm *)&tm_read);
	if (after < before || after - before > sleep_s + 5) {
		say("FAIL", "RTC delta unexpected: %ld seconds", (long)(after - before));
		return TEST_FAIL;
	}
	say("PASS", "%s set/read delta=%ld seconds", dev, (long)(after - before));
	return TEST_PASS;
}

int cmd_rtc_invalid(int argc, char **argv)
{
	const char *dev;
	struct rtc_time bad;
	int fd, rc;

	if (argc != 2) {
		fprintf(stderr, "usage: rtc-invalid DEV\n");
		return TEST_USAGE;
	}

	dev = argv[1];
	fd = open(dev, O_RDONLY);
	if (fd < 0) {
		say("SKIP", "cannot open %s: %s", dev, strerror(errno));
		return TEST_SKIP;
	}
	memset(&bad, 0, sizeof(bad));
	bad.tm_year = 124;
	bad.tm_mon = 12;
	bad.tm_mday = 32;
	bad.tm_hour = 25;
	rc = ioctl(fd, RTC_SET_TIME, &bad);
	close(fd);
	if (rc == 0) {
		say("FAIL", "%s accepted invalid RTC time", dev);
		return TEST_FAIL;
	}
	say("PASS", "%s rejected invalid RTC time: %s", dev, strerror(errno));
	return TEST_PASS;
}
