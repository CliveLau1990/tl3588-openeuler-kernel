// SPDX-License-Identifier: GPL-2.0
/*
 * Small native helper for TL3588 initramfs driver tests.
 *
 * The shell runner owns test selection and reporting. This binary only covers
 * low-level Linux driver interfaces that are awkward to exercise from BusyBox
 * ash alone.
 */

#include <stdio.h>
#include <string.h>

#include "helper-common.h"

struct helper_command {
	const char *name;
	int (*handler)(int argc, char **argv);
	const char *usage;
};

static const struct helper_command commands[] = {
	{ "uart", cmd_uart,
	  "uart DEV BAUD STOPBITS PARITY LOOPS TIMEOUT_MS PAYLOAD" },
	{ "gpio-toggle", cmd_gpio_toggle,
	  "gpio-toggle GPIO LOOPS" },
	{ "gpio-edge", cmd_gpio_edge,
	  "gpio-edge IN_GPIO OUT_GPIO EDGE TRANSITIONS DELAY_US" },
	{ "can-rw", cmd_can_rw,
	  "can-rw IFACE BITRATE LOOPS TIMEOUT_MS MODE" },
	{ "tcp-http", cmd_tcp_http,
	  "tcp-http HOST PORT PATH TIMEOUT_MS" },
	{ "udp-echo", cmd_udp_echo,
	  "udp-echo HOST PORT TIMEOUT_MS MESSAGE" },
	{ "raw-eth", cmd_raw_eth,
	  "raw-eth IFACE DST_MAC ETHERTYPE TIMEOUT_MS LOOPS" },
	{ "timer", cmd_timer,
	  "timer PERIOD_US COUNT MODE TOLERANCE_PCT" },
	{ "rtc-read-set", cmd_rtc_read_set,
	  "rtc-read-set DEV YEAR MON MDAY HOUR MIN SEC SLEEP_S" },
	{ "rtc-invalid", cmd_rtc_invalid,
	  "rtc-invalid DEV" },
	{ "spi-loop", cmd_spi_loop,
	  "spi-loop DEV SPEED_HZ LOOPS LEN" },
	{ "pcie-scan", cmd_pcie_scan,
	  "pcie-scan MIN_DEVICES" },
};

int main(int argc, char **argv)
{
	size_t i;

	if (argc < 2) {
		fprintf(stderr, "usage: %s COMMAND [ARGS...]\n", argv[0]);
		return TEST_USAGE;
	}

	for (i = 0; i < ARRAY_SIZE(commands); i++) {
		if (!strcmp(argv[1], commands[i].name))
			return commands[i].handler(argc - 1, argv + 1);
	}

	fprintf(stderr, "unknown command: %s\n", argv[1]);
	return TEST_USAGE;
}
