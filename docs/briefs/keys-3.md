# keys-3: the web key page, then the fork's receive build and every check of keys-screen

Agent: pmr171-dev, Opus high (key handling on the radio and the apps). Call budget 36, hard: about 4 for reading, 12 for item 1, 8 for item 2, 7 for item 3, the last 5 for the report. Items in this order (item 1 needs no build lock, so it comes first). Written 3 Dec 2026 03:19 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/keys-screen`, branch `keys-screen` in main (0e877ad) and in the fork (`uhsdr/`, 182d7bf7: the coordinator put `uhsdr_board.h` first in `pmr171_crypt_glue.c`). Read `docs/reports/keys-screen.md` (all) and `docs/briefs/keys-screen.md` item 3, Leave alone and Checks: they hold for this job too. Search, don't read whole files.

## What to do

1. **Web key page** (`docs/briefs/keys-screen.md` item 3): `web/keys.js` wired into the web app, a page with the four slots (KEY_LIST), passphrase and net name to KEY_SET with the id shown before sending, a clear per slot and clear all with a confirm step built into the page, refused links and ERROR 7 (while sending) in plain words. A `web/test/` test for the page's logic. `node --test web/test/` passes.
2. **The fork builds:** `tools/build-uhsdr.sh firmware-pmr171-rx` stops in `pmr171_uiapps_glue.c`: line 68 "conflicting type qualifiers for 'ks'", and "conflicting types" for `Pmr171UiApps_Up` (`_Bool(void)`), `Pmr171UiApps_Key` and `Pmr171UiApps_Poll`: the header and the file disagree, likely `bool` (UHSDR's `typedef int bool`) against `_Bool`, and a `const` on `ks`. Read the errors and the header, fix them the way the other glue files do (no `<stdbool.h>` in fork headers), and look for the same in the rest of keys-screen's fork changes before building.
3. **Every check, once:** after the lock (below), `firmware-pmr171-rx` with `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file) and its free flash bytes; `firmware-pmr171` with its layout check; panelsim `check.py` (a `timeout` of 590 s): every scene passes, no covers, no new fork warning; the keys scenes Read by eye beside `node tools/mockup-shot.js`'s keys view (fix text position or wording, list the rest); `make -s -C firmware check test` with a `timeout` of 900 s (the last run was cut off at 290 s). Commit and push after each fix, the fork first.

## The build lock

The coordinator's merge check 16 holds the lock from 03:19 UTC for about 25 minutes. Do item 1 and item 2's reading and edits first. Then `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command as the first build, once; if it times out, don't wait again: commit, push, and hand back with the item 3 commands listed as not run. Each check in the foreground with a `timeout` above its length.

## Leave alone

As `docs/briefs/keys-screen.md` says. `firmware/Makefile` changed on master (a doubled block removed); don't merge master in: the coordinator merges. Scratch files under `$CLAUDE_JOB_DIR/tmp/ks-*`.

## Report

Rewrite `docs/reports/keys-screen.md` in place, at most 25 lines: items 1 and 2 of the first brief as they stand, this job's items with commits and tests (by name, with counts), the web page's flow, the picture differences fixed or left, free flash bytes of the receive image, Next (the device check that times a slice, the RNG clock for crypt-data). Branches pushed. Hand back at most 4 lines.
