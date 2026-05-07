// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "helper-common.h"

int cmd_spi_loop(int argc, char **argv)
{
	const char *dev;
	long speed, loops, len, i, j;
	uint8_t mode = SPI_MODE_0, bits = 8;
	int fd;

	if (argc != 5) {
		fprintf(stderr, "usage: spi-loop DEV SPEED_HZ LOOPS LEN\n");
		return TEST_USAGE;
	}

	dev = argv[1];
	speed = parse_long(argv[2], 1, 100000000, "speed_hz");
	loops = parse_long(argv[3], 1, 1000000, "loops");
	len = parse_long(argv[4], 1, 4096, "len");
	fd = open(dev, O_RDWR);
	if (fd < 0) {
		say("SKIP", "cannot open %s: %s", dev, strerror(errno));
		return TEST_SKIP;
	}
	if (ioctl(fd, SPI_IOC_WR_MODE, &mode) < 0 ||
	    ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
	    ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
		close(fd);
		say("FAIL", "cannot configure %s: %s", dev, strerror(errno));
		return TEST_FAIL;
	}
	for (i = 0; i < loops; i++) {
		uint8_t tx[4096], rx[4096];
		struct spi_ioc_transfer tr;

		for (j = 0; j < len; j++)
			tx[j] = (uint8_t)(i + j);
		memset(rx, 0, sizeof(rx));
		memset(&tr, 0, sizeof(tr));
		tr.tx_buf = (uintptr_t)tx;
		tr.rx_buf = (uintptr_t)rx;
		tr.len = (uint32_t)len;
		tr.speed_hz = (uint32_t)speed;
		tr.bits_per_word = bits;
		if (ioctl(fd, SPI_IOC_MESSAGE(1), &tr) < 0) {
			close(fd);
			say("NEEDS_HW", "SPI transfer failed on %s: %s", dev, strerror(errno));
			return TEST_NEEDS_HW;
		}
		if (memcmp(tx, rx, len)) {
			close(fd);
			say("FAIL", "%s loopback mismatch at iteration %ld", dev, i);
			return TEST_FAIL;
		}
	}
	close(fd);
	say("PASS", "%s loopback speed=%ldHz loops=%ld", dev, speed, loops);
	return TEST_PASS;
}
