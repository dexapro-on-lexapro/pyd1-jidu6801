SHELL := /bin/sh
ZIG ?= zig
HOST_CC ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror
export ZIG_GLOBAL_CACHE_DIR := $(CURDIR)/build/zig-global-cache
export ZIG_LOCAL_CACHE_DIR := $(CURDIR)/build/zig-local-cache
export PYTHONPYCACHEPREFIX := $(CURDIR)/build/pycache

.PHONY: all test package sandbox clean
all: build/pyd1-probe build/pyd1-stage build/pyd1-trial build/pyd1-memzero

build:
	mkdir -p build

build/pyd1-probe: src/launcher.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s -fstack-protector-strong $(CFLAGS) -o $@ $<

build/pyd1-stage: src/stager.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s -fstack-protector-strong $(CFLAGS) -o $@ $<

build/pyd1-trial: src/trial.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s -fstack-protector-strong $(CFLAGS) -o $@ $<

build/pyd1-memzero: src/memzero.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s -fstack-protector-strong $(CFLAGS) -o $@ $<

build/pyd1-test: src/launcher.c Makefile | build
	$(HOST_CC) $(CFLAGS) -DPYD1_TESTING -o $@ $<

build/pyd1-host: src/launcher.c Makefile | build
	$(HOST_CC) $(CFLAGS) -o $@ $<

build/pyd1-stage-host: src/stager.c Makefile | build
	$(HOST_CC) $(CFLAGS) -o $@ $<

build/pyd1-trial-host: src/trial.c Makefile | build
	$(HOST_CC) $(CFLAGS) -o $@ $<

build/stock-stub: tests/stock_stub.c | build
	$(HOST_CC) $(CFLAGS) -o $@ $<

test: build/pyd1-probe build/pyd1-stage build/pyd1-trial build/pyd1-test build/pyd1-host build/pyd1-stage-host build/pyd1-trial-host build/stock-stub
	python3 -m unittest discover -s tests -v

package: all test
	python3 tools/package.py

sandbox: build/pid1-sandbox build/stock-stub-arm64

build/pid1-sandbox: tools/pid1-sandbox.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s $(CFLAGS) -o $@ $<

build/stock-stub-arm64: tests/stock_stub.c Makefile | build
	$(ZIG) cc -target aarch64-linux-musl -static -s $(CFLAGS) -o $@ $<

clean:
	rm -rf build dist
