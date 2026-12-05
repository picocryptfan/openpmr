# updglue-1: the radio answers the serial update's messages: backup reads, the hash, the confirm

Agent: pmr171-dev, Opus high (the radio's side of the firmware update). Call budget 40, hard: 6 for reading, 20 for the code and tests, 10 for the checks, 4 for the report. Each build 3-6 min, panelsim about 5 min: run each detached and wait in calls of at most 280 s. A merge check is running as you start: before any build, simulator or test run, wait until `pgrep -f tools/merge-check.sh` prints nothing, in calls of at most 280 s (they count in the budget). Written 5 Dec 2026 06:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Make it seamless for the user. Always." The design is `docs/serial-update.md` (§1-§5; this is job 4 without the handoff itself). Merged into this branch: job 1 (`firmware/fwwriter/`, read `docs/reports/fwwriter.md`) and job 2 (0xB8-0xBF in `firmware/oproto`, `docs/reports/updproto.md`). Another job (fwprog) is writing the writer program and supplies `Pmr171Update_Handoff(const fw_handoff_t*)` and the `fw_handoff_t` header under `firmware/fwwriter/`; until it lands, use a weak stub that refuses.

## Start

Worktree `/home/user/Work/pmr171-wt/updglue`, branch `updglue` in both repositories (main 0b47b74a, fork 16b13988). Read by grepping and reading ranges only: `firmware/oproto/oproto.c` `link_frame` (it answers 0xB8-0xBF with ERROR 1 now), the fork's `pmr171_oproto_glue.c` `on_msg` and its control check, `pmr171_fwupdate_glue.c` and `firmware/fwupdate/` (the current confirm page, `fu_why`'s refusals, the hooks its tests use), the battery meter (`meters_low_battery` and the voltage reading), and panelsim's `fu_scene` in `tools/panelsim/main/sim_main.c`.

## What to do

1. **FLASH_READ** (0xBD, answered with FLASH_DATA 0xBE): inside sectors 1-9 only, else ERROR 3; served while the radio runs, without stalling audio or the display (a read of up to the max payload per frame is fine). It needs control (§4).
2. **UPDATE_GET** (0xBF): UPDATE_STATE with state idle and, when a size is given, the SHA-256 of that many bytes from 0x08020000 (`fw_hash` or the same code), spread over main loop passes if it would hold one pass over about 20 ms.
3. **UPDATE_BEGIN** (0xB8): needs control; `fw_check_image`'s checks; refused while transmitting or with a send waiting (`fu_why`), on a battery under the floor (a setting-free constant for now: 50% of the pack's range, the owner's answer pending; say the value in mV), on a model or variant mismatch (0xFF means not stated). Then the confirm page, the same page and rules as the ROM update's (on top, ▶ yes, any other key no, 30 s), worded for this path. On ▶ call `Pmr171Update_Handoff`. Each answer is an UPDATE_STATE with the state and reason codes of §4.
4. **Bit 28** stays unset in HELLO_ACK; FW_UPDATE (0xB6/0xB7) keeps working as now.
5. **Tests**: host tests of each handler and refusal through hooks, as `fu_enter`'s are; panelsim scenes for the new confirm (whole, on top, the time-out brings the view back), following `fu_scene`.

## Leave alone

`web/`, `firmware/fwwriter/fwwriter.c`'s rules, the writer program and the blob (fwprog's), the store and its format, `tools/swd/`. Sectors 0 and 10-15, the option bytes and the serial EEPROM: never erased or written by anything this job adds, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner goes through `tools/capped.sh`. A program that crashes once is a finding: fix the cause before running it again, never in a loop. Stop every run and every waiter you start; never hand back with one going. Don't change the release name, TX Lock's default or the TX range's default. Scratch goes under `$CLAUDE_JOB_DIR/tmp/ug-*`, never `/tmp`.

## Checks

- the tests you touched or added, by name (`make -s -C firmware build/test_<name>`, run through `tools/capped.sh`), test_oproto among them;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` through `tools/capped.sh`: rc 0, every scene passing, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37, bool order 0 failing, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF, bank 1 free.

Commit and push after each step, in both repositories where both change.

## Report

`docs/reports/updglue.md`, at most 20 lines: the handlers, the refusals and the battery floor, the confirm page's text, the tests and scenes with counts, the checks, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
