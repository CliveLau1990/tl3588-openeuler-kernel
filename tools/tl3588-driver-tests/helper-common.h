/* SPDX-License-Identifier: GPL-2.0 */
#ifndef HELPER_COMMON_H
#define HELPER_COMMON_H

#include <stddef.h>

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

enum test_rc {
	TEST_PASS = 0,
	TEST_FAIL = 1,
	TEST_SKIP = 2,
	TEST_NEEDS_HW = 3,
	TEST_USAGE = 4,
};

void say(const char *status, const char *fmt, ...);
long parse_long(const char *s, long min, long max, const char *name);
int path_exists(const char *path);
long long monotonic_us(void);
int write_text_file(const char *path, const char *text);

int if_index(const char *ifname);
int if_set_up(const char *ifname, int up);

int cmd_uart(int argc, char **argv);
int cmd_gpio_toggle(int argc, char **argv);
int cmd_gpio_edge(int argc, char **argv);
int cmd_can_rw(int argc, char **argv);
int cmd_tcp_http(int argc, char **argv);
int cmd_udp_echo(int argc, char **argv);
int cmd_raw_eth(int argc, char **argv);
int cmd_timer(int argc, char **argv);
int cmd_rtc_read_set(int argc, char **argv);
int cmd_rtc_invalid(int argc, char **argv);
int cmd_spi_loop(int argc, char **argv);
int cmd_pcie_scan(int argc, char **argv);

#endif
