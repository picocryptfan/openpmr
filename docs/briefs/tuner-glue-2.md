# tuner-glue-2: build the tuner glue, fix it, its tests and scene, and the exp 6 question

Agent: pmr171-dev, Opus high (a TX key-up and the protections). Call budget 40, hard: about 4 for reading, 14 for item 1, 8 for item 2, 7 for item 3, the last 7 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:53 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tuner-glue`, branch `tuner-glue` in main (396ac6b) and the fork (`uhsdr/`, 4970858b). The first job wrote the glue but never compiled it (the lock was held). Read `docs/reports/tuner.md` (all; its Next is this job) and `docs/briefs/tuner-glue.md` (what to do, Leave alone: both hold here). Search, don't read whole files.

## What to do

1. **Build and fix:** `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, each with `tools/check-pmr171-layout.sh` on its ELF (bank 1 free bytes; floor 64 KiB); fix every error and every new warning in changed files. The report's Next lists the likely snags (the SET group's row order and uiapps' `ua_menu_rows`, the ids' guards for the upstream build, cap bit 23 set before the board is known). The upstream build (`both` in the merge check) still builds: PMR-171 includes inside `#ifdef PMR171_BOARD`, no `<stdbool.h>` in fork headers.
2. **Tests and the scene:** the relay planner moved into `firmware/tuner/` with a host test (coil codes, one coil of a relay at a time, only changed relays pulsed, 10 ms); panelsim builds with the glue (stubs as needed), a scene for the tuner's menu rows and the tuning text, every scene passing (`check.py`, a `timeout` of 590 s).
3. **The exp 6 question (static, no device):** `docs/reports/expander-audit.md` reads exp 6's code groups as a source latch; the tuner trace (`docs/hardware-reference.md`, search "Tuner relays") reads them as relay coil codes. With `tools/stock-ana.sh` (a `STOCK_ANA_DIR` of your own outside every repository), find the writers and readers of those groups and say which reading holds, or whether both do (a latch that drives coils), with how sure. Put it in the hardware reference in our own words, and in the report what the SWD check before any key-up must read to settle what static can't.

## The build lock

The coordinator's merge check 19 holds it until about 05:00 UTC. Read first, then `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command as the first build, once; if it times out, don't wait again: commit, push, and hand back with the builds listed as not run.

## Checks

As item 1 and 2, then `make -s -C firmware check test` once at the end (a `timeout` of 900 s). Each in the foreground with a `timeout` above its length. Commit and push after each fix, the fork first.

## Report

Rewrite `docs/reports/tuner.md` in place, at most 40 lines: keep the earlier sections short, add this job's fixes, checks (by name with counts, free bytes of both images), the exp 6 finding with how sure, Next (the device test in order: SWD reads before any key-up, then each key-up with the owner there and their OK, into a dummy load at the lowest step). Branches pushed. Hand back at most 4 lines.
