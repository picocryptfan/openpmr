# noise-tools-3: the noise state over the protocol, the DSP panel, the notch width control

Agent: pmr171-dev, Opus high (DSP state and protocol). Call budget 40, hard: about 5 for reading, 12 for item 1, 12 for item 2, 6 for item 3, the last 5 for the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 06:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/noise-tools-3`, branch `noise-tools-3` in main and the fork (`uhsdr/`), both from the coordinator's local merge of hop-glue, noise-tools-2 and release-tools-2 (not yet pushed: a merge check runs on it). Read `docs/reports/noise-tools.md` (all, short; its Next items 3 and 4 are this job). Search, don't read whole files: `firmware/oproto/oproto.h` (the state pushes, the highest id and capability bit now taken: HOP_STATE and CRYPT_STATE were added lately, take the next free ones), `docs/protocol.md`'s message table and version line, the fork's `pmr171_nb.c` (its pulse count), the NR type and notch rows (563-565, 648) in `pmr171_menu_glue.c` or `ui_configuration.h`, how HOP_STATE is pushed on change and on request in the fork's oproto glue (copy that pattern), `web/` (search "DSP", "NR", "notch"), `docs/screen-mockup.html` (search "NB", "notch", "DSP").

## What to do

1. **The noise state over the protocol** (additive, protocol 1.3): the NR type, the NB on and its pulse count, the auto notch on, the manual notch on with its frequency and width, and TONE (the renamed PEAK) on, in the smallest addition (a field in an existing push if its layout allows, or a new id and a capability bit), pushed on each change (the pulse count at most once a second) and on request. `docs/protocol.md`, `test_oproto` cases, and SET_VALUE for each row the app may change if the settings path doesn't already reach them (say which). The web app shows them on its DSP controls and changes them, with a `web/test/` case.
2. **The DSP panel:** the NB pulse count, the NR type and the notch where the mockup draws them (if it has no place, the smallest change to both, and say so); the panelsim scene written but not run.
3. **The notch width control:** a menu step or encoder step for row 648 beside the notch frequency, as the other DSP rows step.

## Leave alone

The TX path and PTT, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port. Another job, glue-fix, works in the hop and crypt glue, `radio_management.c`, the FreeDV and JS8 glue's send refusals and `firmware/cryptlink/`: add beside theirs so a merge keeps both. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/n3-*`.

## Checks

By-name host tests any time (`test_nb`, `test_notch`, `test_oproto`, `test_menuwalk`, any you touch) and `node --test web/test/` if `web/` changes. The coordinator's merge check holds the build lock until about 07:30 UTC: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin noise-tools-3` the first time in each).

## Report

Rewrite `docs/reports/noise-tools.md` in place, at most 32 lines: keep its test figures and the Listen for paragraph; each item with commits and tests (by name, with counts); the protocol addition (id, bit, layout); Next (the ARM builds and panelsim, not run; per-mode copies of the rows; the owner's ear in phase C). Branches pushed (the fork first). Hand back at most 4 lines.
