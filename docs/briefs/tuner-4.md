# tuner-4: exp 6, source latch or tuner coils; cap bit 23; the tuner's panelsim scene

Agent: pmr171-dev, Opus high (relay drive beside the TX path). Call budget 34, hard: about 4 for reading, 14 for item 1, 4 for item 2, 7 for item 3, the last 5 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 05:21 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tuner-4`, branch `tuner-4` in main (4387a12, tuner-glue merged) and the fork (`uhsdr/`, 6f16010c). Read `docs/reports/tuner.md` (all; its Next is this job) and `docs/hardware-reference.md` lines 408-425 (Tuner relays) and 440-446 (the exp 5 and exp 6 rows). Search, don't read whole files: `tools/stock-ana.sh`'s header, the fork's tuner glue (`pmr171_tune_glue.*`, the relay writes and when they happen), where the fork writes exp 5 and exp 6 for the receive and TX source (search the expander glue for the source state), `oproto_link_init` and where `pmr171_board` is set.

## What to do

1. **exp 6** (static, `tools/stock-ana.sh` with a `STOCK_ANA_DIR` of your own outside every repository; no device): exp 6's three 4-bit groups are read both as the source latch (receive codes 4, 0xB, 0xA) and as the tuner's coil codes. Find every writer and reader of exp 6 and of exp 5 bits 9, 10, 13 and 14 in the stock: which strobe latches which group into what, whether the source state and a relay pulse share a group, and what the stock restores after a tune's pulses. Then check our glue against it: with the tuner off (the default), does it write exp 5 or 6 at all; during a pulse, is the source code put back the way the stock does; could a pulse leave the receive or TX path on the wrong source. Fix our glue where it differs, with a host test where the logic allows, or hold the relay writes off behind a build flag until the device check, and say which. `docs/hardware-reference.md` gets the answer in our own words, each finding with how sure.
2. **Cap bit 23:** whether the board is known when `oproto_link_init` sets TUNER_STATE's cap bit; if not, set it once the board is known (and only on a board with the tuner), with the smallest change.
3. **Panelsim scene:** the tuner's rows in UHSDR's SET menu (`MENU_PMR171_SET`) and the tuning text, as a scene in `check.py`; it passes, no covers.

## Leave alone

As `docs/briefs/tuner.md` says, but this job changes the fork's tuner and expander glue where item 1 needs it and panelsim's scene list. `firmware/txpolicy/`, `firmware/txprotect/` read only. No device, no `openocd`, no USB serial port, no key-up. No stock disassembly or byte dumps committed, no values from this unit. Other jobs: crypt-glue works in the fork's crypt, APRS, oproto and menu glue and the status bar (add beside theirs, so a merge keeps both); release-tools works in `tools/` (new scripts) and `docs/release-checklist.md`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/t4-*`.

## Checks

By-name host tests any time (`test_tuner`, any you touch). The ARM builds and panelsim wait in the same command for the merge check's lock: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with the checks listed as not run. Then `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (it waits for other builds by itself), each with `tools/check-pmr171-layout.sh` on its ELF; panelsim `check.py` (a `timeout` of 590 s): all scenes pass but the known keys three if master still fails them. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first (`git push -q -u origin tuner-4` the first time in each).

## Report

Rewrite `docs/reports/tuner.md` in place, at most 30 lines: keep its trace and core sections; item 1's findings with how sure and what changed in the glue; cap bit 23; the scene; commits and tests (by name, with counts); Next (the SWD reads of exp 5 and 6 with the tuner switched, no key-up; then each key-up with the owner there; Waiting on me 23). Branches pushed. Hand back at most 4 lines.
