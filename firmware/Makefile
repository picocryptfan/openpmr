# SPDX-License-Identifier: GPL-3.0-or-later
# PMR-171 open firmware — reconstruction modules.
#
#   make test     build + run the host self-tests
#   make check    -Wall -Wextra -Werror compile of the portable cores
#
# The CAT, channel_manager and txpolicy cores are portable C11 with no hardware deps, so
# they build with the host compiler for testing and CI.

CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -Icat -Ichannel -Itxpolicy -Iinclude
CORE     = cat/cat_proto.c cat/cat_dispatch.c cat/cat_status.c channel/channel_manager.c
TXP      = txpolicy/txpolicy.c txpolicy/txpolicy_plans.c

.PHONY: test check clean
test: build/test_cat build/test_txpolicy
	./build/test_cat
	./build/test_txpolicy

check:
	$(CC) $(CFLAGS) -fsyntax-only $(CORE) $(TXP)
	@echo "cores compile clean"

build/test_cat: $(CORE) test/test_cat.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_txpolicy: $(TXP) test/test_txpolicy.c | build
	$(CC) $(CFLAGS) $^ -o $@

build:
	@mkdir -p build

clean:
	rm -rf build
