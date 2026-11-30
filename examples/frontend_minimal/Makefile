# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
CPPFLAGS ?= -I../../include

# The module's bine_dev_* imports are resolved by the host at load time; Mach-O must be told.
ifeq ($(shell uname -s),Darwin)
PLUGIN_LDFLAGS = -undefined dynamic_lookup
endif

.PHONY: all plugin run clean

all: frontend_minimal

frontend_minimal: main.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -DBINE_SDK_STANDALONE main.c -o $@

plugin: libminimal_frontend.so

libminimal_frontend.so: main.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -shared -fPIC $(PLUGIN_LDFLAGS) main.c -o $@

run: frontend_minimal
	./frontend_minimal

clean:
	rm -f frontend_minimal libminimal_frontend.so
