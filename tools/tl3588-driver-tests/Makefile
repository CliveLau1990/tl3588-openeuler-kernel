# SPDX-License-Identifier: GPL-2.0

HELPER := driver-test-helper
OUT ?= ../../initramfs/usr/bin/$(HELPER)
CC := $(CROSS_COMPILE)gcc
CPPFLAGS += -D_GNU_SOURCE
CFLAGS ?= -O2 -Wall -Wextra
LDFLAGS ?= -static -s
SRCS := driver-test-helper.c common.c netdev.c uart.c gpio.c can.c ethernet.c \
	timer.c rtc.c spi.c pcie.c
OBJS := $(SRCS:.c=.o)

.PHONY: all clean install

all: $(OUT)

$(OUT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c helper-common.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	$(RM) $(OUT) $(OBJS)

install: all
