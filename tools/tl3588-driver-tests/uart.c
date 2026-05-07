// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "helper-common.h"

static speed_t baud_to_constant(long baud)
{
	switch (baud) {
	case 9600: return B9600;
	case 19200: return B19200;
	case 38400: return B38400;
	case 57600: return B57600;
	case 115200: return B115200;
	case 230400: return B230400;
	case 460800: return B460800;
	case 500000: return B500000;
	case 921600: return B921600;
	case 1000000: return B1000000;
	case 1500000: return B1500000;
	case 2000000: return B2000000;
	case 3000000: return B3000000;
	default: return 0;
	}
}

int cmd_uart(int argc, char **argv)
{
	const char *dev, *parity, *payload;
	long baud, stopbits, loops, timeout_ms;
	struct termios tio;
	speed_t speed;
	int fd, saw_rx = 0;
	long i;

	if (argc != 8) {
		fprintf(stderr, "usage: uart DEV BAUD STOPBITS PARITY LOOPS TIMEOUT_MS PAYLOAD\n");
		return TEST_USAGE;
	}

	dev = argv[1];
	baud = parse_long(argv[2], 1, 4000000, "baud");
	stopbits = parse_long(argv[3], 1, 2, "stopbits");
	parity = argv[4];
	loops = parse_long(argv[5], 0, 1000000, "loops");
	timeout_ms = parse_long(argv[6], 0, 600000, "timeout_ms");
	payload = argv[7];

	speed = baud_to_constant(baud);
	if (!speed) {
		say("SKIP", "baud %ld is not supported by this helper", baud);
		return TEST_SKIP;
	}

	fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
	if (fd < 0) {
		say("SKIP", "cannot open %s: %s", dev, strerror(errno));
		return TEST_SKIP;
	}

	if (tcgetattr(fd, &tio) < 0) {
		say("FAIL", "tcgetattr(%s): %s", dev, strerror(errno));
		close(fd);
		return TEST_FAIL;
	}

	cfmakeraw(&tio);
	tio.c_cflag |= CLOCAL | CREAD;
	tio.c_cflag &= ~(PARENB | PARODD | CSTOPB | CSIZE);
	tio.c_cflag |= CS8;
	if (stopbits == 2)
		tio.c_cflag |= CSTOPB;
	if (!strcmp(parity, "even")) {
		tio.c_cflag |= PARENB;
	} else if (!strcmp(parity, "odd")) {
		tio.c_cflag |= PARENB | PARODD;
	} else if (strcmp(parity, "none")) {
		say("FAIL", "unsupported parity %s", parity);
		close(fd);
		return TEST_FAIL;
	}

	cfsetispeed(&tio, speed);
	cfsetospeed(&tio, speed);
	if (tcsetattr(fd, TCSANOW, &tio) < 0) {
		say("FAIL", "tcsetattr(%s): %s", dev, strerror(errno));
		close(fd);
		return TEST_FAIL;
	}

	if (loops == 0) {
		say("PASS", "%s configured baud=%ld stopbits=%ld parity=%s",
		    dev, baud, stopbits, parity);
		close(fd);
		return TEST_PASS;
	}

	for (i = 0; i < loops; i++) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		char buf[256];
		ssize_t n;

		n = write(fd, payload, strlen(payload));
		if (n < 0 && errno != EAGAIN) {
			say("FAIL", "write(%s): %s", dev, strerror(errno));
			close(fd);
			return TEST_FAIL;
		}

		if (poll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLIN)) {
			n = read(fd, buf, sizeof(buf));
			if (n > 0)
				saw_rx = 1;
		}
	}

	close(fd);
	if (!saw_rx) {
		say("NEEDS_HW", "%s configured and transmitted, no peer data received", dev);
		return TEST_NEEDS_HW;
	}

	say("PASS", "%s configured and received peer data", dev);
	return TEST_PASS;
}
