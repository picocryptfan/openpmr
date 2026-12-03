# nbems-forms: emergency message forms (flmsg's format) in the web app, sent and received over the radio's text modes

Agent: pmr171-dev, Opus high (web code that hands text to the radio's sender, which keys TX on the operator's press). Call budget 38, hard: about 5 for reading, 6 for item 1, 14 for item 2, 7 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:17 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/nbems-forms`, branch `nbems-forms` in main (from local master c96f35a, which holds the RTTY and PSK send box and Olivia's receive) and the fork (`uhsdr/`; not changed). Why: the owner's goal is every ham need met by the radio and a phone or laptop with no other software; NBEMS forms are `docs/coverage.md` line 37 (emergency traffic, today fldigi plus flmsg on a laptop). Read that row, `web/README.md`'s decoder and send box sections, `docs/protocol.md` 56-57 (TEXT_SEND, TEXT_STATE). Search, don't read whole files: `web/decoders.js` from 239 (the send box: targets, BUSY, the echo of what went out), `web/decoders-ui.js` (where received text lands per decoder), `web/app.js` (`.on('text', ...)`).

## What to do

1. **The format:** find flmsg's public description of its wrapped message (the `[WRAP:beg]` ... `[WRAP:chksum ...]` `[WRAP:end]` envelope, its checksum's algorithm, and the plain-text field layout of a form file) from W1HKJ's published docs or help pages; say where. Our own code from the description: no fldigi or flmsg source copied (they're GPLv3 under another project: write it fresh and say so). Pick three forms to start: ICS-213 (general message), a radiogram (ARRL's NTS fields) and plain text; say why if you swap one.
2. **Forms in the page:** new `web/nbems.js` (build a form's text, wrap it, unwrap and check a received one: checksum good, bad or cut short) and `web/nbems-ui.js` (fill a form, preview exactly what goes out, Send through the existing send box's path to the radio's current text mode, never a key-up without the operator's press; a received wrapped message found in any decoder's text stream shown as the form, with its checksum state, and saved as a file on the operator's press). Small hooks in `index.html` and `app.js` only. Say which text modes can carry it today (the radio's RTTY and PSK sends; Olivia once its sender lands) and how long a typical ICS-213 takes in each at its speed.
3. **Tests:** `web/test/nbems.test.js` with made-up names, calls and text only: wrap and unwrap round trip, the checksum against at least one value you can derive by hand from the published algorithm (show the working in a comment), a received block split across text pushes, noise before and after, a bad checksum and a cut-short block shown as such, and nothing sent without the press (a fake session).

Update `web/README.md` (short) and `docs/coverage.md` line 37 to "built, untested on the radio" if it becomes so.

## Leave alone

`web/decoders.js`, `web/decoders-ui.js` (use what they export; if a hook there is truly needed, put it in Next instead), `web/olivia*.js`, `web/ft8-ui.js`, `web/spots*`, `web/log*.js` (other jobs'), the protocol and its vectors (no new messages), the fork, `firmware/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/nb-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

`node --test web/test/` whole, and `make -s -C firmware check`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin nbems-forms` the first time). One commit per change; docs in a commit of their own.

## Report

`docs/reports/nbems-forms.md`, at most 20 lines: the format's source and checksum, the forms chosen, which modes carry them and the time for an ICS-213 in each, the files and hooks, the node counts before and after, Next (flarq-style ARQ for long messages over the radio's ARQ, MT63 and MFSK if the owner wants fldigi's other NBEMS modes). Commit it alone. Branch pushed. Hand back at most 4 lines.
