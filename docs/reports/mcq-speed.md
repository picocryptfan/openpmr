# Merge check speed-up (mcq-speed, 17 Dec 2026)

## Phase times before

From the meter-users check of 16 Dec (dc5539cb, start 22:28:12Z, end 23:25:51Z, 57 min 39 s): the timing file
`~/.local/state/openpmr/mcq-timing-meter-users.txt` for the phases after 23:12, and the times the files of
`~/Work/pmr171-wt/meter-users/build/` and its source folders were last written for the ones before. No new full run.

| Phase | Ended (UTC) | Wall time | Evidence |
|---|---|---|---|
| submodules and the five firmware builds | 22:39:37 | about 11 min 25 s | `build/uhsdr` last written; the ELFs at 22:29:51, 22:31:44, 22:33:21, 22:35:56, 22:38:10 |
| pin checks, flash free, app sizes, txtick check | 22:39:56 | about 19 s | panelsim's first file |
| `tools/panelsim/check.py` | 22:52:36 | 12 min 40 s | `build/mc-panelsim.log` |
| rfswitch, boardio, boardchips, pinmap checks | 22:54:11 | 15, 19, 15, 46 s | their `build/mc-*.log` |
| swd tests, txtick tests | about 23:00:42 | about 6 min 21 s, 10 s | txtick test cache; firmware check's first file |
| firmware check test, hamlib | 23:13:44 | about 12 min, 64 s | timing file |
| pmr171 tests, web tests, page load, layout | 23:16:45 | 23 s, 25 s, 8 s, 2 min 5 s | timing file |
| app cargo tests | 23:24:09 | 7 min 24 s | timing file |
| mockup render, closing checks | 23:25:51 | 1 min 41 s, 1 s | timing file |

Not known: the submodule step and each build on its own (the ELF times are link times; each build's own checks run after).

## Change

In 80f9a134 (`tools/merge-check.sh`), the phases that share no files or build outputs run side by side, in six lanes. Each lane writes its own
file under `build/mc-lanes/`; when all are done they go into `build/merge-check.txt` in a fixed order.

| Lane | Phases | Time before, in series |
|---|---|---|
| builds | the five `tools/build-uhsdr.sh` builds (build lock, niced) | about 11 min 25 s |
| elf, after builds | pin checks, flash free, app sizes, rfswitch, boardio, boardchips, pinmap | about 1 min 55 s |
| panelsim | `tools/panelsim/check.py` (its own build in `build/panelsim`, no ELF of the builds) | 12 min 40 s |
| host | txtick check, swd, txtick, pmr171, web tests, page load, layout, mockup | about 11 min 15 s |
| fw | firmware check test, then hamlib (`firmware/build` only) | about 13 min 5 s |
| cargo, after builds | app cargo tests (`app/target` only) | 7 min 24 s |

Checked for "share no files": `firmware/Makefile` builds nothing next to its sources; the fork build leaves only its
own `.o`/`.d` files and `build-ftl/`; panelsim builds into `build/panelsim`; txtick reads sources. Cargo starts when
the builds end, so the two biggest compiles don't overlap (15 GB of memory here).
Every result line is kept. Added: `lanes rc=`, `lanes joined rc=` and `missing result lines rc=` (round 2 below; renamed in round 3).
New file: `build/merge-check-times.txt`, the time each phase ended.

## Time expected after

At least about 19 min (builds then cargo: 11 min 25 s plus 7 min 24 s). How much the lanes stretch each other is not
known; the real run gives it, phase by phase.

## Round 2: Aram's review of a814fe37 (5a02d0a1, a2cd71c9)

1. Blocking: the 26 phase lines and 8 more (start counts, submodules, lanes, join, fx_tx, uhsdr dirty, head moved,
   tracked files) are looked for in `build/merge-check.txt` itself, each starting a line and with an `rc=` digit. A
   failed joining `cat` gives `lanes joined rc=1`. Both go into the verdict in the shell too, so they fail the check
   even when their own line was lost.
2. The verdict's `awk` must succeed, or the result is `FAIL: verdict awk rc=N`; the line check's `awk` likewise.
3. `PMR171_BUILD_CPU_WAIT=0` skips only `busy()`'s CPU test (`tools/build-uhsdr.sh`); the merge check sets it on its five
   builds alone; other callers wait as before. Default chosen: those builds wait for no CPU load, other projects'
   included; low memory, another make of this project and the build lock still hold them.
4. `tools/test-merge-check.sh [REV]`: a copy named `tools/mc-under-test.sh` in a temp git repository, every tool a stub,
   about 15 s. Cases: all pass, failing phase, killed lane, lane exiting 0 with a phase missing, failed join dropping
   a failing line, failed verdict awk, failed layout check, failed `git status`, `busy()` with and without the setting.
5. `flash free rc=1` when the layout check or its `awk` fails or finds no bank 1 line (both ELFs here gave rc 0); uhsdr
   dirty and both file counts are `rc=<count>`, and a failed `git status` gives its own non-zero rc. Lines changed: `flash free rc=N (B):`, `app sizes rc=0, top 10`, `fx_tx symbols in the rx image rc=N`, `uhsdr dirty
after rc=N`; `phase lines missing (...)` is now `missing result lines rc=N (want 0): <list>` (round 3's name).

## Tests

`tools/test-merge-check.sh` on a2cd71c9: 9 of 9 ok. With `a814fe37`: 4 of 9; the join, verdict awk, layout check,
`git status` and `busy()` cases fail there, as the review said. Not run: a real merge check, a build, the host suite.
Round 1's stub copy was named `tools/merge-check.sh`; about 01:10 to 01:11Z the queue waited on it (#67's check).

## Risks and findings

- Line order changes a little; layout (2 min 5 s of 240 s) and mockup (1 min 41 s of 200 s) have less headroom.
- Unchanged: if `arm-none-eabi-nm` fails, fx_tx reads 0; a missing rx ELF fails its build and pin check anyway.
- A watcher of the record for timing sees lines only at the end; read `merge-check-times.txt`.

## Round 4 (ff5d6372, b4f0988a; round 3, b49ef166, renamed `missing result lines`)
`firmware check test` at `make -jN -O` (N = `nproc`, at most 4): no two of its targets write one file (only the `-size` targets, outside it, share `build/m7` and `build/*.arm.o`); `test`'s own recipe still runs its binaries in order. panelsim's scenes run in a `ProcessPoolExecutor` of at most 4, printed in order; a killed worker fails its scene at once (Aram's review: `Pool.imap` hung), `tools/panelsim/test_pool.py` 2 of 2. The check holds `$XDG_RUNTIME_DIR/pmr171-merge-check.lock`; a `tools/build-uhsdr.sh` outside it (no `PMR171_MERGE_CHECK`) prints `waiting: a merge check is running (at most 25 min)` and waits inside its 25-min cap, else `gave up: a merge check ran for 25 min`, rc 3. `tools/test-merge-check.sh` 13 of 13 (10 of 13 on b49ef166).
Times alone not measured yet: a serial before run was stopped at 10 min for the call budget; an after run (both lanes, from 06:32:27Z, load 32 on 8 CPUs) was still going at 06:37Z. Next: the coordinator reads its times and counts, then queues the real check.
