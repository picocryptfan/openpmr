# set-fix-2: the covered-text check per scene, what it flags fixed, the JS8 clipped-row scene

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 3 for reading, 16 for the code, tests and pictures, 6 for the checks, the last 5 for the report. Items in priority order. Written 2 Dec 2026 10:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/set-fix`, branch `set-fix` in both repositories, carrying on from `set-fix` (brief `docs/briefs/set-fix.md`). Read `docs/reports/set-fix.md` (all of it, 25 lines) and the coordinator's lines at its end, then the check's code in `tools/panelsim/check.py` (search `covered`) and where `sim_main.c` sets `pmr171_text_lost = 0`.

## What to do

1. **The check per scene:** reset the covered-text check at each scene's start for scenes past start-up (report Next 2), and decide the short-clear case: a row redrawn by a rect shorter than the font's 16 rows fails, since it leaves old pixels. Rerun panelsim with the glue at a7f322e8 (before) and at the branch's head (after), as `run.sh` in the job folder's `tmp/sf-logs/` does, and list what each catches.
2. **Fix what the after run flags:** the start-up rows (a rect at the font's 16 rows) and the rest; anything large goes in Next with the scene and the text named.
3. **The JS8 scene with the selection on a clipped row** (report Next 4): `js8sel` in `sim_main.c` and `check.py`'s list, passing.
4. Compare the set, modes and one other popup scene's pictures with `node tools/mockup-shot.js`'s (mockup_set, mockup_modes): say what still differs.

## set-fix's checks run (logs in `tmp/sf-logs/`, ended 10:19 UTC)

Panelsim after the fixes: 2/28 scenes pass, and the host build has 1 warning (it had 0): find and fix it. The mockup render passed; `make check test` passed. The rx ARM build stopped after 19 s with `cc1` killed by a signal (the machine, not the code: memory is free now); rerun it once, and if it is killed again, say so and stop the build.

## Leave alone

As `docs/briefs/set-fix.md`'s Leave alone. Scratch files under `$CLAUDE_JOB_DIR/tmp/sf2-*`.

## Checks

Before panelsim, the host suite or the ARM build, wait for any merge check in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`. Then: panelsim `check.py` all scenes pass with no new fork warning; the mockup render passes; one ARM build, `tools/build-uhsdr.sh firmware-pmr171-rx`, and its free bytes; `make -s -C firmware check test` once at the end. Run each in the foreground with a `timeout` under 590 s per call, or detached and waited with `timeout 590 tail --pid` in later calls; never hand back with one still running. Write each checks line only from a finished log.

## Report

Rewrite `docs/reports/set-fix.md` to cover both jobs, at most 30 lines: each item with commits and tests (by name, with counts), what the check caught before and after, what still differs from the mockup, free bytes, Next. Branch pushed in both repositories. Hand back at most 5 lines.
