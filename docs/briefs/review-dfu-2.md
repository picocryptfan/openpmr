# review-dfu-2: review the web flasher's changes since review-dfu, and the new restart-into-updater button against the firmware; fix what is certain

Agent: pmr171-dev, Opus xhigh (code that will erase and write the radio's flash, and a command that restarts the radio). Call budget 26, hard: 4 for reading, 12 for the review, 6 for fixes and their tests, 4 for the checks and report. Run times, both through the cap: the dfu test file takes under 30 s and the web suite about 2 min. Written 4 Dec 2026 00:34 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` (1066b983). review-dfu reviewed up to 2e9dbb75; its report is `docs/reports/review-dfu.md`. Since then, 18 commits: `git diff 2e9dbb75..1066b983 -- web/` (6 files, about 500 lines). Read `docs/reports/dfu-web.md` from "## dfu-web-2" on. Search files by name; don't read them whole when a part will do.

## What to review

1. **The restart-into-updater button** (c351f23d). Check FW_UPDATE (0xB6) and FW_UPDATE_STATE (0xB7) in `web/oproto.js` byte for byte against the firmware on the `usb-entry` branch:
   - the rows: `git show usb-entry:docs/protocol.md | grep -n FW_UPDATE`;
   - the fork's handler: in `/home/user/Work/pmr171-wt/usb-entry/uhsdr` (b4d6c411), search `mchf-eclipse/drivers/pmr171/` for 0xB6 and `Pmr171Update_`.
   Check the frame, the answer codes and their plain words, and that the button can never be sent while a write, erase, backup or verify is in progress, or a second time before an answer.
2. **The changes since 2e9dbb75**:
   - erasing data held past the file (4569c31f);
   - the DNLOAD and status timeouts, and what the page says and does after each;
   - an abort part way through;
   - the guards on which sectors may be erased or written. Sectors 0, 14 and 15 must never be erased or written, whatever the file, and whatever the radio answers.
3. **The test helper `sameBytes`** (900e132f). It must fail on one differing byte at the start, middle and end, and on a length mismatch. A helper that always passes would hide every compare it replaced: prove it with a test.

## Fix

Fix what is certain, each with a test that fails before the fix. List the rest in the report with file:line, the failure, and how sure you are.

## Leave alone

Everything outside `web/`, its tests and the report. The firmware on `usb-entry`: read it, don't change it. If its side is wrong, say so in the report. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/rd2-*`, never `/tmp`.

## Checks

Every node run goes through the memory cap. A run the cap kills is a failure to report; don't raise the cap.
- `/home/user/Work/pmr171-open-source/tools/capped.sh 1500M timeout 120 node --test web/test/dfu.test.js`;
- `/home/user/Work/pmr171-open-source/tools/capped.sh 3G timeout 300 node --test web/test/`: the count passing, and the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/rd2-shot`: rc 0.

Commit and push after each fix, with its test.

## Report

Write `docs/reports/review-dfu-2.md`, at most 30 lines:
- a findings table: severity, file:line, what goes wrong, fixed or not;
- the checks;
- whether `dfu-web` is safe to merge;
- Next.

Commit the report alone. Push the branch. Hand back at most 4 lines.
