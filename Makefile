CC      ?= gcc
WARN    := -Wall -Wextra -Wpedantic -Wshadow
# Without hardware popcount every population count is a library call.
ARCH    := $(shell uname -m)
ifeq ($(ARCH),x86_64)
POPCNT  := -mpopcnt
endif
# EXTRA_CFLAGS lets CI add -Werror without editing the file: make EXTRA_CFLAGS=-Werror
EXTRA_CFLAGS ?=
# Sanitizer builds are far slower; `make debug` raises this so the speed floors still make sense.
GUARD_SLOWDOWN ?= 1
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -O2 $(POPCNT) $(WARN) -Isrc $(EXTRA_CFLAGS)
LIBSRC  := $(filter-out src/main.c,$(wildcard src/*.c))
LIBOBJ  := $(LIBSRC:src/%.c=build/%.o)
LDLIBS  := -lm

.PHONY: all test guard debug san clean bench
all: knight

knight: $(LIBOBJ) build/main.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: src/%.c $(wildcard src/*.h) | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

tests/run_tests: tests/test_main.c $(LIBOBJ) $(wildcard tests/*.h)
	$(CC) $(CFLAGS) -Itests -o $@ tests/test_main.c $(LIBOBJ) $(LDLIBS)

test: knight tests/run_tests
	./tests/run_tests
	sh tests/uci_session.sh ./knight
	sh tests/cli_test.sh ./knight
	sh tests/uci_robust.sh ./knight
	sh tests/uci_book.sh ./knight
	GUARD_SLOWDOWN=$(GUARD_SLOWDOWN) sh tests/guards.sh ./knight

debug:
	$(MAKE) clean
	$(MAKE) GUARD_SLOWDOWN=10 CFLAGS="-std=c11 -D_POSIX_C_SOURCE=200809L -O1 -g $(POPCNT) -fsanitize=address,undefined -fno-omit-frame-pointer $(WARN) -Isrc $(EXTRA_CFLAGS)" test

guard: knight
	sh tests/guards.sh ./knight

bench: knight
	./knight bench

clean:
	rm -rf build knight tests/run_tests
