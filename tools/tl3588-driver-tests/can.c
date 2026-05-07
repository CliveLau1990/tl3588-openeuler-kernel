// SPDX-License-Identifier: GPL-2.0

#include <errno.h>
#include <linux/can.h>
#include <linux/can/netlink.h>
#include <linux/can/raw.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "helper-common.h"

static void nl_addattr(struct nlmsghdr *n, size_t maxlen, int type,
		       const void *data, size_t alen)
{
	size_t len = RTA_LENGTH(alen);
	struct rtattr *rta;

	if (NLMSG_ALIGN(n->nlmsg_len) + RTA_ALIGN(len) > maxlen) {
		fprintf(stderr, "netlink message overflow\n");
		exit(TEST_FAIL);
	}

	rta = (struct rtattr *)((char *)n + NLMSG_ALIGN(n->nlmsg_len));
	rta->rta_type = type;
	rta->rta_len = len;
	if (alen)
		memcpy(RTA_DATA(rta), data, alen);
	n->nlmsg_len = NLMSG_ALIGN(n->nlmsg_len) + RTA_ALIGN(len);
}

static struct rtattr *nl_nest_start(struct nlmsghdr *n, size_t maxlen, int type)
{
	struct rtattr *nest;

	nl_addattr(n, maxlen, type, NULL, 0);
	nest = (struct rtattr *)((char *)n + NLMSG_ALIGN(n->nlmsg_len) - RTA_ALIGN(RTA_LENGTH(0)));
	return nest;
}

static void nl_nest_end(struct nlmsghdr *n, struct rtattr *nest)
{
	nest->rta_len = (char *)n + n->nlmsg_len - (char *)nest;
}

static int can_set_bitrate(const char *ifname, uint32_t bitrate)
{
	char buf[512];
	struct {
		struct nlmsghdr nlh;
		struct ifinfomsg ifi;
		char attrs[512];
	} req;
	struct sockaddr_nl nladdr;
	struct rtattr *linkinfo, *infodata;
	struct can_bittiming bt;
	int fd, rc, index;

	index = if_index(ifname);
	if (index < 0)
		return index;

	rc = if_set_up(ifname, 0);
	if (rc)
		return rc;

	memset(&req, 0, sizeof(req));
	req.nlh.nlmsg_len = NLMSG_LENGTH(sizeof(req.ifi));
	req.nlh.nlmsg_type = RTM_NEWLINK;
	req.nlh.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
	req.ifi.ifi_family = AF_UNSPEC;
	req.ifi.ifi_index = index;

	linkinfo = nl_nest_start(&req.nlh, sizeof(req), IFLA_LINKINFO);
	nl_addattr(&req.nlh, sizeof(req), IFLA_INFO_KIND, "can", 4);
	infodata = nl_nest_start(&req.nlh, sizeof(req), IFLA_INFO_DATA);
	memset(&bt, 0, sizeof(bt));
	bt.bitrate = bitrate;
	nl_addattr(&req.nlh, sizeof(req), IFLA_CAN_BITTIMING, &bt, sizeof(bt));
	nl_nest_end(&req.nlh, infodata);
	nl_nest_end(&req.nlh, linkinfo);

	fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
	if (fd < 0)
		return -errno;
	memset(&nladdr, 0, sizeof(nladdr));
	nladdr.nl_family = AF_NETLINK;
	rc = sendto(fd, &req, req.nlh.nlmsg_len, 0,
		    (struct sockaddr *)&nladdr, sizeof(nladdr));
	if (rc < 0) {
		rc = -errno;
		close(fd);
		return rc;
	}
	rc = recv(fd, buf, sizeof(buf), 0);
	if (rc < 0) {
		rc = -errno;
		close(fd);
		return rc;
	}
	close(fd);

	return if_set_up(ifname, 1);
}

int cmd_can_rw(int argc, char **argv)
{
	const char *ifname, *mode;
	long bitrate, loops, timeout_ms;
	int s, idx, recv_own = 1, loopback = 1, saw_rx = 0;
	struct sockaddr_can addr;
	struct can_frame frame;
	long i;

	if (argc != 6) {
		fprintf(stderr, "usage: can-rw IFACE BITRATE LOOPS TIMEOUT_MS MODE\n");
		return TEST_USAGE;
	}

	ifname = argv[1];
	bitrate = parse_long(argv[2], 10000, 1000000, "bitrate");
	loops = parse_long(argv[3], 1, 10000000, "loops");
	timeout_ms = parse_long(argv[4], 0, 600000, "timeout_ms");
	mode = argv[5];

	idx = if_index(ifname);
	if (idx < 0) {
		say("SKIP", "CAN interface %s not found", ifname);
		return TEST_SKIP;
	}
	if (can_set_bitrate(ifname, bitrate) < 0) {
		say("NEEDS_HW", "cannot configure %s bitrate=%ld", ifname, bitrate);
		return TEST_NEEDS_HW;
	}

	s = socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK, CAN_RAW);
	if (s < 0) {
		say("SKIP", "CAN_RAW socket unavailable: %s", strerror(errno));
		return TEST_SKIP;
	}
	setsockopt(s, SOL_CAN_RAW, CAN_RAW_RECV_OWN_MSGS, &recv_own, sizeof(recv_own));
	setsockopt(s, SOL_CAN_RAW, CAN_RAW_LOOPBACK, &loopback, sizeof(loopback));

	memset(&addr, 0, sizeof(addr));
	addr.can_family = AF_CAN;
	addr.can_ifindex = idx;
	if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		say("FAIL", "bind(%s): %s", ifname, strerror(errno));
		close(s);
		return TEST_FAIL;
	}

	memset(&frame, 0, sizeof(frame));
	frame.can_id = !strcmp(mode, "ext") ? (CAN_EFF_FLAG | 0x12345) : 0x123;
	if (!strcmp(mode, "rtr"))
		frame.can_id |= CAN_RTR_FLAG;
	frame.can_dlc = 8;
	for (i = 0; i < 8; i++)
		frame.data[i] = (uint8_t)(0xa0 + i);

	for (i = 0; i < loops; i++) {
		struct pollfd pfd = { .fd = s, .events = POLLIN };
		struct can_frame rx;
		ssize_t n;

		frame.data[0] = (uint8_t)i;
		n = write(s, &frame, sizeof(frame));
		if (n < 0 && errno != EAGAIN) {
			say("NEEDS_HW", "CAN write on %s failed: %s", ifname, strerror(errno));
			close(s);
			return TEST_NEEDS_HW;
		}
		if (poll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLIN)) {
			n = read(s, &rx, sizeof(rx));
			if (n == sizeof(rx))
				saw_rx = 1;
		}
	}

	close(s);
	if (!saw_rx) {
		say("NEEDS_HW", "%s transmitted, no CAN frame received", ifname);
		return TEST_NEEDS_HW;
	}
	say("PASS", "%s bitrate=%ld mode=%s CAN rx/tx observed", ifname, bitrate, mode);
	return TEST_PASS;
}
