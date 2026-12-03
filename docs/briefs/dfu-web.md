# dfu-web: the web app flashes our image over USB through the chip's ROM updater (WebUSB, DfuSe), with a backup, guards and read-back

Agent: pmr171-dev, Opus high (code that writes the radio's flash). Call budget 45, hard: about 6 for reading, 22 for `dfu.js` and its tests, 9 for the page, the last 8 for the checks and report. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Written 3 Dec 2026 18:05 UTC by the coordinator.

## Why

The owner wants updates from the phone or laptop with no other software. Earlier, of updating by USB stick: "we will hold off on USB flashing until we can do it via an app on the phone or PC". `docs/reports/usb-cable.md` chose this route:
- the chip's ROM updater (STM32H7 system memory, DfuSe over USB, VID 0x0483, PID 0xDF11), reached by a reset into it;
- sectors 1-9 only, vectors last, read-back to verify;
- rollback by a copy read back before each write.

Its plan item 3 is this job. Device test 1 (owner's, later) confirms the ROM route works on this radio, so build and test against a mock device; no device here.

## Start

Worktree `/home/user/Work/pmr171-wt/dfu-web`, branch `dfu-web` in main (1a251eb5). The fork is not changed. Read whole: `docs/reports/usb-cable.md` (37 lines) and `web/README.md` (112 lines; the app's rules: no build step, nothing loaded from the internet). Search, don't read whole files: how `web/link.js` opens WebUSB or serial, how an existing feature module and its `*-ui.js` and test are laid out (pick one small one, such as `channels`), and `tools/make-update.py`'s image checks.

## What to do

1. **`web/dfu.js`**, our own code: DFU 1.1 requests and the DfuSe commands (set address, erase sector, read, write, leave).
   - Select the interface alt setting named for internal flash, and parse its DfuSe memory-layout string.
   - The guards are hard rules. Never erase or write sector 0, sectors 10-15, the option bytes, or any other alt setting. Never send mass erase or read-unprotect.
   - Refuse any address outside 0x08020000-0x0813FFFF (sectors 1-9). Cross-check that range against the parsed layout and refuse on any mismatch.
   - Check the image before anything is erased: size within sectors 1-9; the initial SP in RAM; the reset vector inside the image with its Thumb bit. Use the same checks as `make-update.py` where they exist.
2. **The write order:**
   - read sectors 1-9 back over UPLOAD first (the backup), and keep it (IndexedDB) to offer as a download;
   - erase only the sectors the image covers;
   - write every block except the one holding the vector table, then the vectors last;
   - read back and compare;
   - leave only after a match.
   - A failure at any step stops and says what state the flash is in, and how to recover: the backup file, then the stock file on a USB stick (`docs/install.md`).
3. **Tests, against a mock DfuSe device** (`web/test/dfu.test.js`, `node --test`). Cover:
   - each guard refusing;
   - a wrong layout string;
   - a bad image;
   - the order (vectors last);
   - verify catching a wrong byte;
   - a status error and a poll timeout mid-write;
   - the backup taken before the first erase.
4. **The page:** an "Update firmware" section, following the app's existing style.
   - Pick the file; it shows the image's size and checks.
   - Then: backup (download offered), confirm, write with progress, verify.
   - Until the radio is in its updater it says how to get there: "the radio's update command arrives in a later image" (the fork job). Plain words, no hype.

## Leave alone

The fork, the protocol's vectors, the store's format, `tools/swd/`, the other web modules beyond one line to load this one. No device, no USB, no `openocd`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/dw-*`, never `/tmp`. No code copied from webdfu or any other project: our own code, with the DFU spec and RM0433 as references. Stop every run you start.

## Checks

`timeout 300 node --test web/test/` (count passing, names of any failing), and `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/dw-shot` if the page changed (rc 0). Commit and push after each item (`git push -q -u origin dfu-web` the first time).

## Report

`docs/reports/dfu-web.md`, at most 25 lines:
- the guards, each with its test;
- the write order;
- the backup;
- what the owner sees, step by step;
- tests;
- what device test 2 must check (`usb-cable.md` plan item 4);
- Next.

Commit it alone. Push the branch. Hand back at most 4 lines.
