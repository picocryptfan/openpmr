# swr-ui: the SWR sweep's scenes and key bar, the linked screen's text, the Modes list's ticks

Agent: pmr171-dev, Opus high (fork screens next to the TX keying). Call budget 36, hard: about 6 for reading, 18 for the code and scenes, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 10 calls and put it in Next. Written 3 Dec 2026 01:12 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/swr-ui`, branch `swr-ui` in main and in the fork (`uhsdr/`), from master 44226fb (local commits not yet on origin's master; your branch push carries them) and fork 5d7ae9d7. Read `docs/reports/swr-sweep.md` item 2 and its Next, and `docs/reports/ui-tidy.md` lines 11 and 15. Then search, don't read whole files: `b_swr` in the fork's `pmr171_uiapps.c` (or wherever the key bar's "sweep: off" is), `pmr171_swrsweep_glue.c`'s public calls, how `tools/panelsim/sim_main.c` seeds a scene and how `check.py` lists scenes, the linked screen's bottom text (search the fork for "Hold MENU for"), and `pmr171_mode_keys` (id 553) and every reader of it.

## What to do

1. **Scenes:** panelsim scenes for a finished sweep (curve, best match, marker), live mode running, and the receive image's refusal of START, each by ticking the sweep engine with made-up readings in the sim (never a real key-up path), each checked against the mockup's `swr` view (`node tools/mockup-shot.js`, Read the PNGs by eye). One line per difference; fix only text position or wording, list the rest.
2. **Key bar:** the TX image's key bar says "sweep: off" where the sweep now runs: make it say what the keys do now, as the mockup's `swr` view shows; mockup first if the text isn't in it.
3. **Linked screen:** the bottom text loses "the apps." at the panel's edge: reword or rewrap so it fits, and make the mockup's same view say the same words.
4. **Modes list ticks:** the press-list ticks read `pmr171_mode_keys` (id 553), which no menu sets now. If nothing else gives them meaning, take the ticks off the Modes list and stop reading the id (it stays reserved, never reused, no format change); if something does, say what in the report and leave them.

## Leave alone

The TX path and PTT, the sweep engine's stops and the policy's rules (`firmware/swrsweep/`, `firmware/txpolicy/`, the txprotect glue: read, don't change; if one needs a change, say why in Next), the store's format, sectors 0, 14, 15, the serial EEPROM, `tools/swd/`. No device, no USB serial port. Another job, hop-core, works at the same time in `firmware/hop/` and `firmware/oproto/`: if you touch `firmware/Makefile`'s lists, add to them so a merge keeps theirs too. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/su-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_uiapps`, `test_uimodes`, `test_uikeys`, `test_swrsweep`, `test_menuwalk` and anything you touch). Panelsim, the mockup render, the ARM builds and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Panelsim `check.py` takes over 280 s: give its call a `timeout` of 590 s. Then `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; at the end `tools/build-uhsdr.sh firmware-pmr171`, then `tools/build-uhsdr.sh firmware-pmr171-rx` with `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file); `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/swr-ui.md`, at most 25 lines: each item with commits and tests (by name, with counts); the scenes and each picture difference, fixed or left; the key bar's text; the linked screen's words; what the ticks turned out to be and what was done; free flash bytes of the receive image; Next. Branches pushed. Hand back at most 4 lines.
