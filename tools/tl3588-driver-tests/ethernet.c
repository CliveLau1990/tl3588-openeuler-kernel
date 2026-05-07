// SPDX-License-Identifier: GPL-2.0

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "helper-common.h"

static int bind_socket_to_env_iface(int fd)
{
	const char *ifname = getenv("DT_ETH_IFACE");

	if (!ifname || !*ifname)
		return 0;

	if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE,
		       ifname, strlen(ifname) + 1) < 0)
		return -errno;

	return 0;
}

static int connect_with_timeout(int fd, const struct sockaddr *addr,
				socklen_t len, int timeout_ms)
{
	int flags, rc, err = 0;
	socklen_t errlen = sizeof(err);
	struct pollfd pfd = { .fd = fd, .events = POLLOUT };

	flags = fcntl(fd, F_GETFL, 0);
	fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	rc = connect(fd, addr, len);
	if (rc == 0)
		goto done;
	if (errno != EINPROGRESS)
		return -errno;
	rc = poll(&pfd, 1, timeout_ms);
	if (rc <= 0)
		return rc == 0 ? -ETIMEDOUT : -errno;
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &errlen) < 0)
		return -errno;
	if (err)
		return -err;
done:
	fcntl(fd, F_SETFL, flags);
	return 0;
}

int cmd_tcp_http(int argc, char **argv)
{
	const char *host, *port_s, *path;
	long timeout_ms;
	struct sockaddr_in addr;
	char req[256], buf[512];
	int fd, rc;

	if (argc != 5) {
		fprintf(stderr, "usage: tcp-http HOST PORT PATH TIMEOUT_MS\n");
		return TEST_USAGE;
	}

	host = argv[1];
	port_s = argv[2];
	path = argv[3];
	timeout_ms = parse_long(argv[4], 1, 600000, "timeout_ms");
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) {
		say("SKIP", "TCP socket unavailable: %s", strerror(errno));
		return TEST_SKIP;
	}
	rc = bind_socket_to_env_iface(fd);
	if (rc) {
		close(fd);
		say("NEEDS_HW", "cannot bind TCP socket to %s: %s",
		    getenv("DT_ETH_IFACE"), strerror(-rc));
		return TEST_NEEDS_HW;
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(parse_long(port_s, 1, 65535, "port"));
	if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
		close(fd);
		say("FAIL", "HOST must be an IPv4 address in initramfs: %s", host);
		return TEST_FAIL;
	}
	rc = connect_with_timeout(fd, (struct sockaddr *)&addr, sizeof(addr), timeout_ms);
	if (rc) {
		close(fd);
		say("NEEDS_HW", "cannot connect %s:%s: %s", host, port_s, strerror(-rc));
		return TEST_NEEDS_HW;
	}
	snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
	if (write(fd, req, strlen(req)) < 0) {
		close(fd);
		say("FAIL", "TCP write to %s:%s failed: %s", host, port_s, strerror(errno));
		return TEST_FAIL;
	}
	rc = read(fd, buf, sizeof(buf));
	close(fd);
	if (rc <= 0) {
		say("NEEDS_HW", "no TCP response from %s:%s", host, port_s);
		return TEST_NEEDS_HW;
	}
	say("PASS", "received %d TCP bytes from %s:%s", rc, host, port_s);
	return TEST_PASS;
}

int cmd_udp_echo(int argc, char **argv)
{
	const char *host, *msg;
	long port, timeout_ms;
	struct sockaddr_in addr;
	struct pollfd pfd;
	char buf[512];
	int fd, rc;

	if (argc != 5) {
		fprintf(stderr, "usage: udp-echo HOST PORT TIMEOUT_MS MESSAGE\n");
		return TEST_USAGE;
	}

	host = argv[1];
	port = parse_long(argv[2], 1, 65535, "port");
	timeout_ms = parse_long(argv[3], 1, 600000, "timeout_ms");
	msg = argv[4];
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0) {
		say("SKIP", "UDP socket unavailable: %s", strerror(errno));
		return TEST_SKIP;
	}
	rc = bind_socket_to_env_iface(fd);
	if (rc) {
		close(fd);
		say("NEEDS_HW", "cannot bind UDP socket to %s: %s",
		    getenv("DT_ETH_IFACE"), strerror(-rc));
		return TEST_NEEDS_HW;
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
		close(fd);
		say("FAIL", "HOST must be an IPv4 address in initramfs: %s", host);
		return TEST_FAIL;
	}
	sendto(fd, msg, strlen(msg), 0, (struct sockaddr *)&addr, sizeof(addr));
	pfd.fd = fd;
	pfd.events = POLLIN;
	rc = poll(&pfd, 1, timeout_ms);
	if (rc <= 0) {
		close(fd);
		say("NEEDS_HW", "no UDP response from %s:%ld", host, port);
		return TEST_NEEDS_HW;
	}
	rc = read(fd, buf, sizeof(buf));
	close(fd);
	say("PASS", "received %d UDP bytes from %s:%ld", rc, host, port);
	return TEST_PASS;
}

#define RAW_ETH_MAGIC "tl3588-driver-test"
#define RAW_ETH_MAGIC_LEN 18
#define RAW_ETH_SEQ_OFF (14 + RAW_ETH_MAGIC_LEN)
#define RAW_ETH_FRAME_LEN 64

static int parse_mac(const char *s, unsigned char mac[6])
{
	unsigned int b[6];
	int i;

	if (sscanf(s, "%x:%x:%x:%x:%x:%x",
		   &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6)
		return -1;
	for (i = 0; i < 6; i++) {
		if (b[i] > 0xff)
			return -1;
		mac[i] = b[i];
	}
	return 0;
}

static void put_be32(unsigned char *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static int raw_eth_matches(const unsigned char *frame, ssize_t len,
			   const unsigned char src[6],
			   const unsigned char dst[6],
			   long ethertype, uint32_t seq)
{
	if (len < RAW_ETH_SEQ_OFF + 4)
		return 0;
	if (memcmp(frame, src, 6))
		return 0;
	if (memcmp(frame + 6, dst, 6))
		return 0;
	if (((unsigned int)frame[12] << 8 | frame[13]) != (unsigned int)ethertype)
		return 0;
	if (memcmp(frame + 14, RAW_ETH_MAGIC, RAW_ETH_MAGIC_LEN))
		return 0;
	return frame[RAW_ETH_SEQ_OFF] == (uint8_t)(seq >> 24) &&
	       frame[RAW_ETH_SEQ_OFF + 1] == (uint8_t)(seq >> 16) &&
	       frame[RAW_ETH_SEQ_OFF + 2] == (uint8_t)(seq >> 8) &&
	       frame[RAW_ETH_SEQ_OFF + 3] == (uint8_t)seq;
}

int cmd_raw_eth(int argc, char **argv)
{
	const char *ifname;
	unsigned char dst[6], src[6];
	struct ifreq ifr;
	struct sockaddr_ll addr, bind_addr, from;
	unsigned char frame[RAW_ETH_FRAME_LEN], rx[1600];
	long ethertype, timeout_ms, loops, i;
	long long min_us = 0, max_us = 0, total_us = 0;
	int fd, idx;

	if (argc != 6) {
		fprintf(stderr, "usage: raw-eth IFACE DST_MAC ETHERTYPE TIMEOUT_MS LOOPS\n");
		return TEST_USAGE;
	}

	ifname = argv[1];
	if (parse_mac(argv[2], dst)) {
		say("FAIL", "invalid destination MAC %s", argv[2]);
		return TEST_FAIL;
	}
	ethertype = parse_long(argv[3], 0x600, 0xffff, "ethertype");
	timeout_ms = parse_long(argv[4], 1, 600000, "timeout_ms");
	loops = parse_long(argv[5], 1, 100000, "loops");
	idx = if_index(ifname);
	if (idx < 0) {
		say("SKIP", "network interface %s not found", ifname);
		return TEST_SKIP;
	}
	if (if_set_up(ifname, 1) < 0) {
		say("NEEDS_HW", "cannot bring %s up before raw Ethernet send", ifname);
		return TEST_NEEDS_HW;
	}
	fd = socket(AF_PACKET, SOCK_RAW, htons((uint16_t)ethertype));
	if (fd < 0) {
		say("SKIP", "AF_PACKET unavailable: %s", strerror(errno));
		return TEST_SKIP;
	}
	memset(&bind_addr, 0, sizeof(bind_addr));
	bind_addr.sll_family = AF_PACKET;
	bind_addr.sll_protocol = htons((uint16_t)ethertype);
	bind_addr.sll_ifindex = idx;
	if (bind(fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
		close(fd);
		say("FAIL", "cannot bind AF_PACKET on %s: %s", ifname, strerror(errno));
		return TEST_FAIL;
	}
	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
	if (ioctl(fd, SIOCGIFHWADDR, &ifr) < 0) {
		close(fd);
		say("FAIL", "cannot read %s MAC: %s", ifname, strerror(errno));
		return TEST_FAIL;
	}
	memcpy(src, ifr.ifr_hwaddr.sa_data, 6);
	memset(frame, 0, sizeof(frame));
	memcpy(frame, dst, 6);
	memcpy(frame + 6, src, 6);
	frame[12] = (uint8_t)(ethertype >> 8);
	frame[13] = (uint8_t)ethertype;
	memcpy(frame + 14, "tl3588-driver-test", 18);
	memset(&addr, 0, sizeof(addr));
	addr.sll_family = AF_PACKET;
	addr.sll_ifindex = idx;
	addr.sll_halen = ETH_ALEN;
	memcpy(addr.sll_addr, dst, 6);
	for (i = 0; i < loops; i++) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		uint32_t seq = (uint32_t)(i + 1);
		long long start_us, deadline_us, latency_us;
		int rc;

		put_be32(frame + RAW_ETH_SEQ_OFF, seq);
		start_us = monotonic_us();
		if (sendto(fd, frame, sizeof(frame), 0,
			   (struct sockaddr *)&addr, sizeof(addr)) < 0) {
			close(fd);
			say("NEEDS_HW", "raw Ethernet send failed on %s: %s",
			    ifname, strerror(errno));
			return TEST_NEEDS_HW;
		}
		deadline_us = start_us + timeout_ms * 1000LL;

		for (;;) {
			socklen_t from_len = sizeof(from);
			long long remaining_us = deadline_us - monotonic_us();
			ssize_t n;

			if (remaining_us <= 0) {
				close(fd);
				say("NEEDS_HW", "no raw Ethernet echo from %s after %ld ms",
				    argv[2], timeout_ms);
				return TEST_NEEDS_HW;
			}
			rc = poll(&pfd, 1, (int)((remaining_us + 999) / 1000));
			if (rc <= 0) {
				close(fd);
				say("NEEDS_HW", "no raw Ethernet echo from %s after %ld ms",
				    argv[2], timeout_ms);
				return TEST_NEEDS_HW;
			}

			memset(&from, 0, sizeof(from));
			n = recvfrom(fd, rx, sizeof(rx), 0,
				     (struct sockaddr *)&from, &from_len);
			if (n < 0) {
				if (errno == EINTR)
					continue;
				close(fd);
				say("FAIL", "raw Ethernet receive failed on %s: %s",
				    ifname, strerror(errno));
				return TEST_FAIL;
			}
			if (from.sll_pkttype == PACKET_OUTGOING)
				continue;
			if (!raw_eth_matches(rx, n, src, dst, ethertype, seq))
				continue;
			break;
		}

		latency_us = monotonic_us() - start_us;
		if (!min_us || latency_us < min_us)
			min_us = latency_us;
		if (latency_us > max_us)
			max_us = latency_us;
		total_us += latency_us;
	}
	close(fd);
	say("PASS", "raw Ethernet echo on %s loops=%ld latency_us min/avg/max=%lld/%lld/%lld",
	    ifname, loops, min_us, total_us / loops, max_us);
	return TEST_PASS;
}
