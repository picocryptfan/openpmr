# dfu-web-4: the runaway in the never-answering status path, and the button that restarts the radio into its updater

Agent: pmr171-dev, Opus high (the page that will erase and write the radio's flash). Call budget 26, hard: 3 for reading, 8 for item 1, 7 for item 2, 8 for the checks and report. Run times: one test file takes under 30 s and the web suite about 2 min, both through the cap. Written 4 Dec 2026 00:16 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` (4569c31f). dfu-web-3's report section is uncommitted in `docs/reports/dfu-web.md`: leave its words as they are and commit it first ("Report: dfu-web-3"). Read the item 1 diff with `git show 4569c31f -- web/dfu.js`. Search the other files by name; don't read them whole.

## What to do

1. **The runaway.** Since 4569c31f, the test "a status request that never answers times out" in `web/test/dfu.test.js` grows memory without bound: past 1.4 GB in 10 s under the cap. Before that commit, the whole file peaked at 113 MB. Uncapped, it filled the machine's memory and swap (about 40 GB) and took the session down twice. Find the loop and fix it in `web/dfu.js`, not in the test. A status that never answers must stop the job, with the phase the test expects. Then check every loop in `web/dfu.js` that waits on the updater has a cap and says why it gave up, and add a test where one is missing. Report the file's peak memory after the fix.
2. **The "Restart the radio into its updater" button.** This is dfu-web-3's item 3, as its brief (`docs/briefs/dfu-web-3.md`) gives it. Read the two new rows with `git show usb-entry:docs/protocol.md | grep -n FW_UPDATE`. Add FW_UPDATE (0xB6) and FW_UPDATE_STATE (0xB7) to `web/oproto.js`'s codec with a round-trip test. The button sends FW_UPDATE and shows the answer in plain words. Never send it while the page shows a write in progress.

## Leave alone

Everything outside `web/dfu*.js`, `web/oproto.js`, `web/link.js` (only if item 2 needs it), their tests, the update section of `web/index.html` and the report. `docs/protocol.md`: its rows arrive with usb-entry's merge. The guards to sectors 1-9 stay as they are. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/d4-*`, never `/tmp`.

## Checks

Every node run goes through the memory cap; never run `node --test` without it. A run the cap kills is a failure to report; don't raise the cap.
- one file: `/home/user/Work/pmr171-open-source/tools/capped.sh 1500M timeout 120 node --test web/test/dfu.test.js`;
- the suite: `/home/user/Work/pmr171-open-source/tools/capped.sh 3G timeout 300 node --test web/test/`: give the count passing, and the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/d4-shot`: rc 0.

Commit and push after each item, with its tests.

## Report

Add a section "dfu-web-4" to `docs/reports/dfu-web.md`, at most 10 lines:
- the loop: its cause and fix, and the peak memory before and after;
- the button and the codec, with their tests;
- the checks;
- Next.

Commit the report alone. Push the branch. Hand back at most 4 lines.
