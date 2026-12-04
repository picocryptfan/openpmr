# review-dfu: review the web app's USB flasher before it ever meets the radio; fix what is certain

Agent: pmr171-dev, Opus xhigh (code that will erase and write the radio's flash). Call budget 28, hard: about 4 for reading, 14 for the review, 6 for fixes and their tests, the last 4 for the checks and report. Written 3 Dec 2026 18:12 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` in main (3b6f8af8); you carry on from that job. Read whole: `docs/reports/dfu-web.md`, `web/dfu.js` (362 lines), `web/dfu-ui.js` (105), and `docs/reports/usb-cable.md` §1-3. Search `web/test/dfu.test.js` (275) by test name; don't read it whole.

## What to check, each with a verdict (sound, bug or risk) and how known

1. **No path reaches outside sectors 1-9** (0x08020000-0x0813FFFF): the hard rule.
   - The DfuSe write address (address pointer plus (block - 2) times the transfer size), so any wrong block number, transfer size or pointer is refused.
   - Erase is always the 5-byte form; the 1-byte mass erase is never sent.
   - No read-unprotect; no other alt setting or option bytes.
   - The layout parser on the strings the H7 ROM gives. Use RM0433 and AN3156 from what you know, labelled: one bank or two listed, sector counts and sizes, extra spaces. An odd string must refuse, never guess.
2. **The backup and the stop points.**
   - A refused or short UPLOAD (a read-protected chip, say) must stop before any erase, with a plain message.
   - Check every failure after the first erase: what the message says the flash holds and how to recover. It must be true for each.
   - Is the backup complete and checked before the first erase?
3. **The write.**
   - Erase covers every sector the image touches, and only those.
   - The body is verified before the vectors are written, and the vectors are verified after.
   - Leave goes to 0x08000000, the stock bootloader that boots 0x08020000. Is that right, and what if the vectors don't verify?
   - Polling honours the device's poll timeout, with a cap. A sector erase on the H7 takes seconds, so check the cap allows for it.
4. **The page.** The owner can't start a write without the file's checks passing, a backup done and a confirm. Progress and errors are in plain words, and nothing claims success before verify.

## Leave alone

Everything outside `web/dfu*.js`, `web/test/dfu.test.js` and the update section of `web/index.html`. No device, no USB. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/rv-*`, never `/tmp`.

## Checks

If code changed: `timeout 300 node --test web/test/` (count passing, names of any failing) and `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/rv-shot` (rc 0). Commit and push after each fix, with a test for each.

## Report

`docs/reports/review-dfu.md`, at most 25 lines:
- a table: item, verdict, how known, fix or none;
- tests;
- what device test 2 must check that a mock can't;
- Next.

Commit it alone. Push the branch. Hand back at most 4 lines.
