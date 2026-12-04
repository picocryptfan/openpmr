# dfu-web-3: a write leaves sectors 1-9 equal to the file, a cap of backups per radio, and the button that asks the radio into its updater

Agent: pmr171-dev, Opus high (the page that will erase and write the radio's flash). Call budget 24, hard: about 3 for reading, 7 for item 1, 3 for item 2, 5 for item 3, the last 6 for the checks and report. Written 3 Dec 2026 18:47 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` in main (adf8acfd); you carry on from dfu-web-2. Read the "dfu-web-2" section of `docs/reports/dfu-web.md`. For item 3, read the two new rows with `git show usb-entry:docs/protocol.md | grep -n 'FW_UPDATE'` (branch `usb-entry`, not merged yet). Search `web/dfu.js`, `web/dfu-ui.js`, `web/oproto.js`, `web/link.js` and their tests by name; don't read them whole.

## What to do

1. **After any write, sectors 1-9 hold exactly the file, with blank (`0xFF`) past its end.** Today, writing a shorter file leaves the old image's bytes in the sectors past it. dfu-web-2 skipped erasing blank trailing sectors on a rollback, on the coordinator's instruction, and that instruction was wrong.
   - Use the backup taken before the write to see which sectors past the file still hold data, and erase those too. Erase nothing that is already blank, and nothing outside 1-9.
   - The read-back covers every sector erased, and the blank ones must read `0xFF`.
   - Tests: a long image, then a shorter one, reads back as the short one plus blank; a rollback from a backup file reads back equal to that backup across all 9 sectors.
2. **Backups per radio.** Keep at most 3 startable backups per radio, grouped by the USB serial number, or as one group when there is none. Always keep the newest backup taken before a write that didn't finish (the write-started mark). Keep at most 2 that won't start, across all radios. Test it.
3. **"Restart the radio into its updater" button**, shown while the app is connected to the radio over its usual link.
   - It sends FW_UPDATE (`0xB6`) and shows the FW_UPDATE_STATE (`0xB7`) answer in plain words:
     - OK: press ▶ on the radio to confirm, then connect to the updater here;
     - busy: a confirm is already up;
     - refused, with the reason: transmitting, a TX request waiting, or a low battery.
   - Add both messages to `web/oproto.js`'s codec, with a round-trip test.
   - Never send it while the page shows a write in progress.

## Leave alone

Everything outside `web/dfu*.js`, `web/oproto.js`, `web/link.js` (only if item 3 needs it), their tests and the update section of `web/index.html`. `docs/protocol.md`: its rows arrive with `usb-entry`'s merge, so don't edit it here. The guards to sectors 1-9 stay as they are, and nothing here may widen them. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/d3-*`, never `/tmp`.

## Checks

These take under 3 minutes in all:
- `timeout 300 node --test web/test/`: give the count passing, and the names of any failing;
- `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/d3-shot`: rc 0.

Commit and push after each item, with its tests.

## Report

Append a section "dfu-web-3" to `docs/reports/dfu-web.md`, at most 12 lines:
- each item, done or not, and its tests;
- the erase time added by item 1, as a guess from the sector count;
- Next.

Commit it alone. Push the branch. Hand back at most 4 lines.
