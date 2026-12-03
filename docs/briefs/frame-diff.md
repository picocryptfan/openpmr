# frame-diff: explain the three panelsim end frames that changed, and review the new band rule

Agent: pmr171-dev, Opus high (the display path; a check that guards every image). Call budget 24, hard: about 3 for reading, 12 for items 1-2, 4 for item 3, the last 5 for a fix's checks and the report. Written 3 Dec 2026 16:47 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Work in `/home/user/Work/pmr171-wt/set-hang`, branch `set-hang` in main (503c82e8) and the fork (ad5b497a); its job has ended, you carry it on. Read `docs/reports/set-hang.md` and `docs/reports/panel-speed.md` (25 lines each) and `tools/panelsim/README.md` by section. The base, untouched by panel-speed and set-hang, is checked out at `/home/user/Work/pmr171-wt/rx-deaf` (main f65c0bc9 plus a report, fork 4f130707): use it read only; panelsim's outputs there land in its gitignored `build/`, which you delete after.

## What to do

1. Run every panelsim scene on the base and on `set-hang`, and compare the end frames pixel by pixel (`compare.py` if it does this). Say how many of 41 match.
2. panel-speed found three that differ: `linked` (1186 px), `startup` and `startfail` (316 px each), cause unknown; there may be others now (the app list lost two entries). For each scene that differs: where the pixels are, what they show in each (look at a crop), and which change made it. A difference the brief's changes should make (the two apps gone) is fine; say so. A draw that is wrong (text missing, a box a pixel off, a colour changed, something left from the frame before) is fixed in the draw, not in the check.
3. Review the covered-text check's new band rule (main 6e661087, `tools/panelsim/check.py`): a band that writes every row of a text's box now counts as a redraw. Could a band that erases text, or draws different text, pass every check? If the box checks (lit and wanted pixels) would catch it, show it with a quick scene or a one-off run in scratch. If not, tighten the rule so the box's end pixels must match the text that was printed.

## Leave alone

The protocol and `web/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, the clock tree and `spibus.h`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/fd-*`, never `/tmp`. Stop every run you start, and check it's gone.

## Checks

Only if code changed: panelsim on every scene, `make -s -C firmware check`, then `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` once each (shared lock; never two; once more if one gives up), `tools/check-pmr171-layout.sh` on each: quote the result lines, warnings at 37 each, bank 1 free. Commit and push each step (`git push -q`, both repositories where both change).

## Report

`docs/reports/frame-diff.md`, at most 15 lines: the match count, each difference and its cause, fixed or fine, the band rule's verdict, tests and layout lines if code changed, Next. Commit it alone. Push. Hand back at most 4 lines.
