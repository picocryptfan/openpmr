# dfu-web-6: the two findings review-dfu-2 left open

Agent: pmr171-dev, Opus high (the page that will erase and write the radio's flash). Call budget 14, hard: 2 for reading, 4 for each fix with its test, 4 for the checks and report. Run times, both through the cap: the dfu test file takes under 30 s and the web suite about 2 min. Written 4 Dec 2026 00:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` (ac3522d5). Read `docs/reports/review-dfu-2.md`. Search files by name; don't read them whole.

## What to do

Each fix gets a test that fails before the fix:
1. **Medium, `web/dfu-ui.js:27`.** After a reconnect, the restart button stays live even with the "write started" mark set. With that mark set, every path that sends the radio off to run its image must stay closed until a whole write and verify pass: the restart button, "Restart without writing", and a reconnect.
2. **Low, `web/dfu.js:289`.** A backup that fails after a part-written write says "Nothing on the radio has changed". It must say what is true: the radio's flash was part written, and what to do next.

## Leave alone

Everything outside `web/`, its tests and the report. Sectors 0, 14 and 15 guards stay as they are. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/d6-*`, never `/tmp`.

## Checks

Every node run goes through the memory cap; a run the cap kills is a failure to report, not a cap to raise:
- `/home/user/Work/pmr171-open-source/tools/capped.sh 1500M timeout 120 node --test web/test/dfu.test.js`;
- `/home/user/Work/pmr171-open-source/tools/capped.sh 3G timeout 300 node --test web/test/`: the count passing, and the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/d6-shot`: rc 0.

Commit and push after each fix, with its test.

## Report

Add a section "dfu-web-6" to `docs/reports/dfu-web.md`, at most 6 lines: each fix with its test, the checks, Next. Commit it alone. Push the branch. Hand back at most 4 lines.
