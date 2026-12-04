# dfu-web-5: the button that restarts the radio into its updater, a DNLOAD that never answers, and byte compares that can't run away

Agent: pmr171-dev, Opus high (the page that will erase and write the radio's flash). Call budget 24, hard: 3 for reading, 9 for item 1, 4 for item 2, 3 for item 3, 5 for the checks and report. Run times, both through the cap: the dfu test file takes under 30 s and the web suite about 2 min. Written 4 Dec 2026 00:31 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` (3cc46559). Read the dfu-web-3 and dfu-web-4 sections of `docs/reports/dfu-web.md`. The runaway was a stale `deepEqual` on a 128 KB sector: node's diff of two large arrays filled memory. The coordinator fixed it in 3cc46559, and the suite now passes 205/205 under the cap. Search files by name; don't read them whole.

## What to do

1. **The "Restart the radio into its updater" button**: dfu-web-3's item 3, as `docs/briefs/dfu-web-3.md` gives it. Read the two new rows with `git show usb-entry:docs/protocol.md | grep -n FW_UPDATE`. Add FW_UPDATE (0xB6) and FW_UPDATE_STATE (0xB7) to `web/oproto.js`'s codec with a round-trip test. The button sends FW_UPDATE and shows the answer in plain words:
   - OK: press ▶ on the radio to confirm, then connect to the updater here;
   - busy: a confirm is already up;
   - refused, with the reason: transmitting, a TX request waiting, or a low battery.
   Never send it while the page shows a write in progress, and test that.
2. **A DNLOAD that never answers.** Add a test, like the one for a status that never answers, for a data block and for an erase. The job stops with the phase it reached and a plain message.
3. **Byte compares that can't run away.** In `web/test/dfu.test.js`, every compare of an array over 4 KB goes through a helper. The helper finds the first differing offset and fails with a short message: the offset, the two bytes and the lengths. Never a `deepEqual` that diffs the whole array.

## Leave alone

Everything outside `web/dfu*.js`, `web/oproto.js`, `web/link.js` (only if item 1 needs it), their tests, the update section of `web/index.html` and the report. `docs/protocol.md`: its rows arrive with usb-entry's merge. The guards to sectors 1-9 stay as they are. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/d5-*`, never `/tmp`.

## Checks

Every node run goes through the memory cap; never run `node --test` without it. A run the cap kills is a failure to report; don't raise the cap.
- `/home/user/Work/pmr171-open-source/tools/capped.sh 1500M timeout 120 node --test web/test/dfu.test.js`;
- `/home/user/Work/pmr171-open-source/tools/capped.sh 3G timeout 300 node --test web/test/`: give the count passing (the line starting `ℹ pass`), and the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/d5-shot`: rc 0.

Commit and push after each item, with its tests.

## Report

Add a section "dfu-web-5" to `docs/reports/dfu-web.md`, at most 10 lines:
- each item, done or not, with its tests;
- the checks;
- Next.

Commit the report alone. Push the branch. Hand back at most 4 lines.
