# demo-caps: the demo radio shows the Keys and GPS sections, and a zero-size canvas draws nothing

Agent: pmr171-dev, Sonnet (demo answers and a guard, with tests). Call budget 28, hard: about 4 for reading, 10 for item 1, 6 for item 2, 4 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:30 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/demo-caps`, branch `demo-caps` in main (from `web-try`, 8a7eb6a). The fork is not changed. Read `docs/reports/web-try.md` (30 lines: the faults left, items 1 and 2, and the `drawImage` error at `web/app.js:290`). Search, don't read whole files: in `web/demo.js`, the caps line (about line 60) and how a message is answered (the JS8 case near line 158 is one); in `web/keys-ui.js`, which messages the Keys section sends and expects (KEY_SET, KEY_LIST, CRYPT_STATE, HOP_STATE: their rows in `docs/protocol.md`); the GPS section's file and its messages; `web/test/` for an existing demo test to copy.

## What to do

1. **Keys in the demo:** the demo radio claims `CAP_CRYPT` and answers the key messages as `docs/protocol.md` says: KEY_SET stores a slot's name and a flag that a key is set (never the key or passphrase, not even in the demo), KEY_LIST lists them, CRYPT_STATE and HOP_STATE report what the page set. The Keys section then shows and works in the demo. A `web/test/` case that drives the demo through a key set, a list and Crypt on and off.
2. **GPS in the demo:** the demo radio claims the GPS cap and sends a made-up fix (a fixed spot in the ocean, a moving time, a few satellites) at the rate the real radio would; the GPS section shows it. A `web/test/` case.
3. **The canvas:** `web/app.js:290`'s `drawImage` skips a canvas whose width or height is 0 (as when a section is hidden), with a `web/test/` case if the function can be reached from a test, else say so.

Then rerun `timeout 400 node tools/web-walk.js $CLAUDE_JOB_DIR/tmp/dc-walk chromium 1280` and the same at 390: the Keys and GPS sections show, no console errors.

## Leave alone

The fork, `firmware/`, `pmr171/`, the protocol and its vectors, the CSP, every section's real-radio behaviour (only the demo radio and the one guard change). No device, no USB serial port, no Bluetooth. Don't touch `STATUS.md` or `docs/status-archive.md`. Screenshots stay in scratch: never commit an image. Scratch files under `$CLAUDE_JOB_DIR/tmp/dc-*`, never `/tmp`.

## Checks

`node --test web/test/ 2>&1 | grep -E '^. (tests|pass|fail) '` before and after. No builds: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin demo-caps` the first time). One commit per change: never a test file in the report's commit.

## Report

Add a "demo-caps" section to `docs/reports/web-try.md`, at most 10 lines, keeping the file at most 42: each item with its commits and tests, the walk's result at both widths, node's counts. Branch pushed. Hand back at most 4 lines.
