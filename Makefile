# SPDX-FileCopyrightText: 2026 Phosphor Works Team
# SPDX-License-Identifier: GPL-3.0-or-later
#
# doomfire-stria: pure Stria port of doomfire. Works with GNU make and BSD make.

STRIA ?= stria
STRIA_NATIVE ?= stria_native
CC ?= cc
CFLAGS ?= -O2
WARNINGS = -Wall -Wextra -Wpedantic -Werror
STD = -std=c11
PREFIX ?= /usr/local

GEN_C = doomfire_stria_gen.c
STRIA_SRCS = stria.toml src/main.stria src/fire.stria src/sys/posix.stria

all: doomfire-stria

$(GEN_C): $(STRIA_SRCS)
	$(STRIA) emit-c . -o $(GEN_C)

doomfire-stria: $(GEN_C)
	$(CC) $(STD) $(WARNINGS) $(CFLAGS) $(CPPFLAGS) $(LDFLAGS) -o $@ $(GEN_C) -lm

# Standalone Linux x86-64 ELF64 binary with no C compiler, linker, or libc.
doomfire-stria-native: $(STRIA_SRCS)
	$(STRIA_NATIVE) build-native . -o $@

# AddressSanitizer and UndefinedBehaviorSanitizer build.
doomfire-stria-san: $(GEN_C)
	$(CC) $(STD) $(WARNINGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
		$(CPPFLAGS) $(LDFLAGS) -o $@ $(GEN_C) -lm

test:
	$(STRIA) test .

install: doomfire-stria
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 755 doomfire-stria "$(DESTDIR)$(PREFIX)/bin/doomfire-stria"

clean:
	rm -f doomfire-stria doomfire-stria-native doomfire-stria-san $(GEN_C) *.o
	rm -rf .stria-cache

.PHONY: all test install clean
