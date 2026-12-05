# fwint-1: the serial update joined up: the confirm's ▶ hands over to the writer

Agent: pmr171-dev, Opus high (the path that rewrites the radio's firmware). Call budget 35, hard: 6 for reading, 12 for the code and tests, 13 for the checks, 4 for the report. Each build 3-6 min, panelsim about 5 min: run each detached and wait in calls of at most 280 s. A release build (`tools/build-twice.sh`) holds the build lock as you start: your builds wait for it by themselves. Written 5 Dec 2026 18:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Make it seamless for the user. Always." The design is `docs/serial-update.md`. This branch already merges fwprog (the writer program in sectors 8-9, `fw_handoff_t` in `firmware/fwwriter/fw_handoff.h`, `Pmr171Update_Handoff`; report `docs/reports/fwprog.md`) and updglue (FLASH_READ, UPDATE_GET, UPDATE_BEGIN and the confirm; on ▶ a weak stub `Pmr171Update_SerialGo(fw_begin_t, port)` refuses; report `docs/reports/updglue.md`). Read both reports' Next and risk lines first.

## Start

Worktree `/home/user/Work/pmr171-wt/fwint`, branch `fwint` in both repositories (main 817e87d2, fork 98724416; the merges were clean).

## What to do

1. **Join them**: `Pmr171Update_SerialGo` fills `fw_handoff_t` from the BEGIN (magic, version, the link and port, size, SHA-256, first 32 bytes, chunk size, model, variant, the battery reading, the floor) and calls `Pmr171Update_Handoff`; the weak stub goes. A host test that the block is filled field by field from a BEGIN, if the hooks allow it.
2. **The writer's long steps feed the watchdog**: the two SHA-256 passes at the end kick the IWDG every 64 KB or so (fwprog's open risk), with a test in `test_fwwriter` or `test_fwprog` that counts the kicks.
3. **Bit 28 stays unset** in the app's HELLO_ACK: the coordinator sets it after the device runs.
4. **The checks fwprog and updglue left**: layout check 7 on the final fork commit (fwprog's fix 4b5f602e for "__aeabi_idiv0"), the boot image (`firmware-pmr171-boot`, check 7's "no writer there"), panelsim with the three `sulink*` scenes (64 expected), and bool order on the pmr171 build.

## Leave alone

`web/`, the store and its format, `tools/swd/`, `fwwriter.c`'s rules except item 2, the release name, TX Lock's default and the TX range's default. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause first, never in a loop. Stop every run and every waiter you start, and check by working folder that nothing of yours is left (`for p in /proc/[0-9]*; do readlink $p/cwd; done | grep -c fwint`). Scratch goes under `$CLAUDE_JOB_DIR/tmp/fi-*`, never `/tmp`.

## Checks

Found with a search for the changed modules across the build files and check scripts (fwwriter, fwupdate, oproto): 
- by name through `tools/capped.sh`: `make -s -C firmware build/test_fwwriter build/test_fwprog build/test_serupd build/test_oproto build/test_fwupdate`, each run;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-boot`: warnings 37 and 4, bool order 0 failing, flash guard passing, layout checks 1-7 ok on each, sectors 8-9 free bytes.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/fwint.md`, at most 20 lines: the join, the kicks, every check with its result, the device runs in order (from fwprog's report, with what each needs: the ST-Link restore ready, the owner's OK for each flash write, no key-up), Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
