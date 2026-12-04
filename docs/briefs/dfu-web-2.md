# dfu-web-2: the good backup is never lost, a restart without writing, and rollback from a backup file

Agent: pmr171-dev, Opus high (the page that will erase and write the radio's flash). Call budget 25, hard: about 3 for reading, 7 for item 1, 3 for item 2, 5 for item 3, the last 7 for the checks and report. Written 3 Dec 2026 18:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` in main (2e9dbb75); you carry on from dfu-web and review-dfu. Read `docs/reports/review-dfu.md` (23 lines) and `web/dfu-ui.js` (about 110 lines) whole. Search `web/dfu.js` and `web/test/dfu.test.js` by name; don't read them whole.

## What to do

1. **The good backup is never replaced by a bad one** (review-dfu's open item). Today a backup taken on a reconnect after a failed write becomes the one the page offers.
   - Each backup record gets a verdict from the image checks run on its sectors 1-9: bootable, or not (vectors erased or wrong).
   - Before the first erase, write a "write started" mark in the store; clear it after the vectors verify. A reconnect that finds the mark says so in plain words: the flash is part written, and the backup from before is the one to keep.
   - The page offers the newest bootable backup first, and lists the others with time and verdict. Never delete a bootable one on its own; keep at most 4, dropping the oldest not-bootable first.
   - If the updater gives a USB serial number (ST's ROM derives one from the chip's id: a guess until device test 1), keep it with each backup. Offer only that radio's backups, and say when a backup came from another radio.
   - With the mark set and a bootable backup kept, a write may go ahead without a fresh backup.
2. **Restart without writing.** A button, enabled while connected and idle, sends the same leave as after a write. It says the radio should start as before, and to power it off and on if it doesn't.
3. **Rollback from a backup file.** Writing a backup file (sectors 1-9, 1,179,648 bytes) must pass the same image checks and write order as an update. Trim trailing `0xFF` sectors so only the used ones are erased, and say that's what it does. Add a test: a backup taken from the mock, written back, reads back equal.

## Leave alone

Everything outside `web/dfu*.js`, `web/test/dfu.test.js` and the update section of `web/index.html`. The guards to sectors 1-9 stay as they are; nothing here may widen them. The protocol command that restarts the radio into its updater is another job (`usb-entry`); don't add its button. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/d2-*`, never `/tmp`.

## Checks

`timeout 300 node --test web/test/` (count passing, names of any failing) and `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/d2-shot` (rc 0). Commit and push after each item, with its tests.

## Report

Append a section "dfu-web-2" to `docs/reports/dfu-web.md`, at most 15 lines:
- each item, done or not, and its tests;
- what the owner sees after a failed write and a reconnect;
- what device test 1 must check (the serial number);
- Next.

Commit it alone. Push the branch. Hand back at most 4 lines.
