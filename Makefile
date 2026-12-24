# SPDX-FileCopyrightText: 2026 Phosphor Works Team
# SPDX-License-Identifier: GPL-3.0-or-later
#
# doomfire-stria: Stria port of doomfire. Works with GNU make and BSD make.

STRIA ?= stria
CC ?= cc
CFLAGS ?= -O2
WARNINGS = -Wall -Wextra -Wpedantic -Werror
BRIDGE_WARNINGS = $(WARNINGS) -Wconversion -Wsign-conversion -Wshadow \
	-Wstrict-prototypes -Wmissing-prototypes -Wcast-qual -Wvla
STD = -std=c11
BRIDGE_INC = -Isrc/sys
BRIDGE_DEFS = -D_POSIX_C_SOURCE=200809L
PREFIX ?= /usr/local

GEN_C = doomfire_stria_gen.c
STRIA_SRCS = stria.toml src/main.stria src/fire.stria src/sys/posix.stria src/sys/posix_bridge.h
BRIDGE_C = src/sys/posix_bridge.c

all: doomfire-stria

$(GEN_C): $(STRIA_SRCS)
	$(STRIA) emit-c . -o $(GEN_C)

doomfire_stria_gen.o: $(GEN_C) src/sys/posix_bridge.h
	$(CC) $(STD) $(BRIDGE_INC) $(WARNINGS) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(GEN_C)

posix_bridge.o: $(BRIDGE_C) src/sys/posix_bridge.h
	$(CC) $(STD) $(BRIDGE_INC) $(BRIDGE_DEFS) $(BRIDGE_WARNINGS) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(BRIDGE_C)

doomfire-stria: doomfire_stria_gen.o posix_bridge.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ doomfire_stria_gen.o posix_bridge.o -lm

# AddressSanitizer and UndefinedBehaviorSanitizer build.
doomfire-stria-san: $(GEN_C) $(BRIDGE_C) src/sys/posix_bridge.h
	$(CC) $(STD) $(BRIDGE_INC) $(WARNINGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
		$(CPPFLAGS) -c -o doomfire_stria_gen_san.o $(GEN_C)
	$(CC) $(STD) $(BRIDGE_INC) $(BRIDGE_DEFS) $(BRIDGE_WARNINGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
		$(CPPFLAGS) -c -o posix_bridge_san.o $(BRIDGE_C)
	$(CC) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
		$(LDFLAGS) -o $@ doomfire_stria_gen_san.o posix_bridge_san.o -lm
	rm -f doomfire_stria_gen_san.o posix_bridge_san.o

test:
	$(STRIA) test .

install: doomfire-stria
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 755 doomfire-stria "$(DESTDIR)$(PREFIX)/bin/doomfire-stria"

clean:
	rm -f doomfire-stria doomfire-stria-san $(GEN_C) doomfire_stria_gen.o posix_bridge.o \
		doomfire_stria_gen_san.o posix_bridge_san.o
	rm -rf .stria-cache src/sys/.stria-cache

.PHONY: all test install clean
