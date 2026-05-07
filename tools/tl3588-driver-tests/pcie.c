// SPDX-License-Identifier: GPL-2.0

#include <dirent.h>
#include <stdio.h>

#include "helper-common.h"

int cmd_pcie_scan(int argc, char **argv)
{
	long min_devices;
	DIR *dir;
	struct dirent *de;
	int count = 0, with_bar = 0;

	if (argc != 2) {
		fprintf(stderr, "usage: pcie-scan MIN_DEVICES\n");
		return TEST_USAGE;
	}

	min_devices = parse_long(argv[1], 0, 10000, "min_devices");
	dir = opendir("/sys/bus/pci/devices");
	if (!dir) {
		say("SKIP", "PCI sysfs is unavailable");
		return TEST_SKIP;
	}
	while ((de = readdir(dir))) {
		char path[512];
		FILE *f;

		if (de->d_name[0] == '.')
			continue;
		count++;
		snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/resource", de->d_name);
		f = fopen(path, "r");
		if (f) {
			char line[128];

			while (fgets(line, sizeof(line), f)) {
				unsigned long long start, end, flags;

				if (sscanf(line, "%llx %llx %llx", &start, &end, &flags) == 3 &&
				    start && end >= start) {
					with_bar++;
					break;
				}
			}
			fclose(f);
		}
	}
	closedir(dir);
	if (count < min_devices) {
		say("NEEDS_HW", "PCI devices=%d expected-at-least=%ld", count, min_devices);
		return TEST_NEEDS_HW;
	}
	say("PASS", "PCI devices=%d devices-with-BAR=%d", count, with_bar);
	return TEST_PASS;
}
