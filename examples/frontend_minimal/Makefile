# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
CPPFLAGS ?= -I../../include

.PHONY: all plugin run clean

all: frontend_minimal

frontend_minimal: main.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -DBINE_SDK_STANDALONE main.c -o $@

plugin: libminimal_frontend.so

libminimal_frontend.so: main.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -shared -fPIC main.c -o $@

run: frontend_minimal
	./frontend_minimal

clean:
	rm -f frontend_minimal libminimal_frontend.so
