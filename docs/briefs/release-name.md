# release-name: the release name on the radio's screen and in HELLO_ACK (checklist gap A)

Agent: pmr171-dev, Opus high (fork UI and the protocol). Call budget 24, hard: about 4 for reading, 8 for item 1, 8 for item 2, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:05 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/release-name`, branch `release-name` in main and the fork (`uhsdr/`), both from the coordinator's local master (f9785cc, fork 468f1efe). Read `docs/release-checklist.md` gap A (search "- A."), the header of `tools/release-version.sh` (how it writes `PMR171_RELEASE_NAME` into the fork's `drivers/pmr171/pmr171_release.h`, and what the header holds when no release is set). Search, don't read whole files: where the fork's menu and splash show `UHSDR_VERSION` (and the "About" or "Firmware info" rows), HELLO_ACK's layout in `firmware/oproto/oproto.h` and `docs/protocol.md`, how `web/` shows the radio's version after HELLO.

## What to do

1. **On the radio:** where the screen and the menu show the firmware's version, a PMR-171 build shows `PMR171_RELEASE_NAME` (with UHSDR's version kept beside it, as "based on UHSDR 2.12.2" or shorter to fit), and a build with no release set shows a plain dev name with the commit if one is at hand (say what). Non-PMR-171 builds unchanged.
2. **Over the protocol:** HELLO_ACK carries the release name additively (a field after the existing ones, or the smallest addition the layout allows; the protocol's version rule in `docs/protocol.md` says how), with `test_oproto` cases; the web app shows it where it shows the radio's version, with a `web/test/` case.

## Leave alone

The TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `tools/release-*.sh` but reading. No device, no `openocd`, no USB serial port. Other jobs work in the hop and crypt glue, the DSP pop-up and NOISE_STATE: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/rn-*`.

## Checks

By-name host tests any time (`test_oproto`, `test_menuwalk`, any you touch; `make -s -C firmware check test` is allowed, host only) and `node --test web/test/`. The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, with the full and the RX-only image's flags, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin release-name` the first time in each). One commit per change.

## Report

`docs/reports/release-name.md`, at most 20 lines: what the screen, the menu and HELLO_ACK show in a release build and a dev build, the protocol addition, commits and tests (by name, with counts); update the checklist's gap A to say what's left. Branches pushed (the fork first). Hand back at most 4 lines.
