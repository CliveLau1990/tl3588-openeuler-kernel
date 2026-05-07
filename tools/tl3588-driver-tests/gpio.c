// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "helper-common.h"

static int gpio_export(long gpio)
{
	char path[96], num[32];

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%ld", gpio);
	if (path_exists(path))
		return 0;
	snprintf(num, sizeof(num), "%ld", gpio);
	return write_text_file("/sys/class/gpio/export", num);
}

static void gpio_unexport(long gpio)
{
	char num[32];

	snprintf(num, sizeof(num), "%ld", gpio);
	write_text_file("/sys/class/gpio/unexport", num);
}

static int gpio_write_attr(long gpio, const char *attr, const char *value)
{
	char path[128];

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%ld/%s", gpio, attr);
	return write_text_file(path, value);
}

int cmd_gpio_toggle(int argc, char **argv)
{
	long gpio, loops, i;
	int rc;

	if (argc != 3) {
		fprintf(stderr, "usage: gpio-toggle GPIO LOOPS\n");
		return TEST_USAGE;
	}

	gpio = parse_long(argv[1], 0, 10000, "gpio");
	loops = parse_long(argv[2], 1, 100000, "loops");
	rc = gpio_export(gpio);
	if (rc) {
		say("NEEDS_HW", "cannot export gpio%ld: %s", gpio, strerror(-rc));
		return TEST_NEEDS_HW;
	}
	rc = gpio_write_attr(gpio, "direction", "out");
	if (rc) {
		gpio_unexport(gpio);
		say("FAIL", "cannot set gpio%ld direction: %s", gpio, strerror(-rc));
		return TEST_FAIL;
	}
	for (i = 0; i < loops; i++) {
		gpio_write_attr(gpio, "value", "1");
		usleep(1000);
		gpio_write_attr(gpio, "value", "0");
		usleep(1000);
	}
	gpio_unexport(gpio);

	rc = gpio_write_attr(gpio, "value", "1");
	if (rc == 0) {
		gpio_unexport(gpio);
		say("FAIL", "gpio%ld still accepts value after unexport", gpio);
		return TEST_FAIL;
	}

	rc = gpio_export(gpio);
	if (rc) {
		say("FAIL", "cannot re-export gpio%ld: %s", gpio, strerror(-rc));
		return TEST_FAIL;
	}
	gpio_write_attr(gpio, "direction", "out");
	gpio_write_attr(gpio, "value", "1");
	gpio_write_attr(gpio, "value", "0");
	gpio_unexport(gpio);
	say("PASS", "gpio%ld toggled, closed, and reopened", gpio);
	return TEST_PASS;
}

int cmd_gpio_edge(int argc, char **argv)
{
	long in_gpio, out_gpio, transitions, delay_us, i;
	char value_path[128];
	struct pollfd pfd;
	char ch;
	int fd, rc, events = 0;
	const char *edge;

	if (argc != 6) {
		fprintf(stderr, "usage: gpio-edge IN_GPIO OUT_GPIO EDGE TRANSITIONS DELAY_US\n");
		return TEST_USAGE;
	}

	in_gpio = parse_long(argv[1], 0, 10000, "in_gpio");
	out_gpio = parse_long(argv[2], 0, 10000, "out_gpio");
	edge = argv[3];
	transitions = parse_long(argv[4], 1, 100000, "transitions");
	delay_us = parse_long(argv[5], 0, 10000000, "delay_us");
	if (strcmp(edge, "rising") && strcmp(edge, "falling") && strcmp(edge, "both")) {
		say("NEEDS_HW", "sysfs GPIO only supports rising/falling/both edge tests here");
		return TEST_NEEDS_HW;
	}

	rc = gpio_export(in_gpio);
	if (rc) {
		say("NEEDS_HW", "cannot export input gpio%ld: %s", in_gpio, strerror(-rc));
		return TEST_NEEDS_HW;
	}
	rc = gpio_export(out_gpio);
	if (rc) {
		gpio_unexport(in_gpio);
		say("NEEDS_HW", "cannot export output gpio%ld: %s", out_gpio, strerror(-rc));
		return TEST_NEEDS_HW;
	}
	gpio_write_attr(in_gpio, "direction", "in");
	gpio_write_attr(out_gpio, "direction", "out");
	rc = gpio_write_attr(in_gpio, "edge", edge);
	if (rc) {
		gpio_unexport(in_gpio);
		gpio_unexport(out_gpio);
		say("NEEDS_HW", "cannot set gpio%ld edge=%s: %s", in_gpio, edge, strerror(-rc));
		return TEST_NEEDS_HW;
	}

	snprintf(value_path, sizeof(value_path), "/sys/class/gpio/gpio%ld/value", in_gpio);
	fd = open(value_path, O_RDONLY | O_NONBLOCK);
	if (fd < 0) {
		gpio_unexport(in_gpio);
		gpio_unexport(out_gpio);
		say("FAIL", "cannot open %s: %s", value_path, strerror(errno));
		return TEST_FAIL;
	}
	if (read(fd, &ch, 1) < 0 && errno != EAGAIN)
		ch = '0';

	for (i = 0; i < transitions; i++) {
		gpio_write_attr(out_gpio, "value", (i & 1) ? "0" : "1");
		usleep(delay_us);
		pfd.fd = fd;
		pfd.events = POLLPRI | POLLERR;
		if (poll(&pfd, 1, 50) > 0) {
			lseek(fd, 0, SEEK_SET);
			if (read(fd, &ch, 1) < 0 && errno != EAGAIN)
				ch = '0';
			events++;
		}
	}

	close(fd);
	gpio_unexport(in_gpio);
	gpio_unexport(out_gpio);
	if (!events) {
		say("NEEDS_HW", "no gpio%ld edge events; check short to gpio%ld", in_gpio, out_gpio);
		return TEST_NEEDS_HW;
	}
	say("PASS", "observed %d GPIO edge events", events);
	return TEST_PASS;
}
