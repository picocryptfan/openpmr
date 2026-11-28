# SPDX-License-Identifier: GPL-3.0-or-later
# PMR-171 open firmware — reconstruction modules.
#
#   make test     build + run the host self-tests
#   make check    -Wall -Wextra -Werror compile of the portable cores
#
# The CAT, channel_manager, txpolicy, calib, softi2c, expander and rfpath cores are portable C11 with no hardware deps, so
# they build with the host compiler for testing and CI.

CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -Icat -Ichannel -Itxpolicy -Icalib -Isofti2c -Iexpander -Irfpath -Iinclude
CORE     = cat/cat_proto.c cat/cat_dispatch.c cat/cat_status.c channel/channel_manager.c
TXP      = txpolicy/txpolicy.c txpolicy/txpolicy_plans.c
CAL      = calib/calib.c
EXP      = softi2c/softi2c.c expander/expander.c
RFP      = rfpath/rfpath.c

.PHONY: test check clean
test: build/test_cat build/test_txpolicy build/test_calib build/test_expander build/test_rfpath
	./build/test_cat
	./build/test_txpolicy
	./build/test_calib
	./build/test_expander
	./build/test_rfpath

check:
	$(CC) $(CFLAGS) -fsyntax-only $(CORE) $(TXP) $(CAL) $(EXP) $(RFP)
	@echo "cores compile clean"

build/test_cat: $(CORE) test/test_cat.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_txpolicy: $(TXP) test/test_txpolicy.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_calib: $(CAL) test/test_calib.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_expander: $(EXP) test/test_expander.c | build
	$(CC) $(CFLAGS) $^ -o $@

build/test_rfpath: $(EXP) $(RFP) test/test_rfpath.c | build
	$(CC) $(CFLAGS) $^ -o $@

build:
	@mkdir -p build

clean:
	rm -rf build
