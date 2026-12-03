# web-logger: the contest logger and the repeater directory import in the web app (coverage 47, 82)

Agent: pmr171-dev, Opus high (app code). Call budget 40, hard: about 5 for reading, 16 for item 1, 11 for item 2, 4 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 08:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/web-logger`, branch `web-logger` in main (from master, 44256f6). The fork is not changed. The owner's goal: every ham need met by the radio and a phone or laptop with no other software. `docs/coverage.md` rows "contests and exchanges" and "repeater directory import" say what each needs. Search, don't read whole files: `web/log.js` (records, ADIF, the duplicate rule, the store) and `web/log-ui.js` (the page, confirm steps); `web/channels.js` (CSV and CHIRP import, writing memories over the link) and its page; how `web/cw.js` sends text to the radio's CW keyer (the text queue); how `web/test/` tests a page.

## What to do

1. **Contest mode in the logbook:** a contest set on the log page (name, the exchange's fields: RST, serial, zone, state or province, section, a free field; which the contest uses is the operator's choice, with presets for a few common shapes), serial numbers counted per contest, a dupe check per band and mode as the call is typed (shown before logging), the exchange sent by the radio's CW keyer or typed out for voice ("599 014"), and a Cabrillo 3 export for the contest's records with the header the operator fills in. Contest records are ordinary log records with contest fields, so ADIF export keeps them (`CONTEST_ID`, `SRX`, `STX`, `SRX_STRING`, `STX_STRING`). `web/test/` cases: the dupe rule, serials, the Cabrillo lines.
2. **The repeater directory import:** on the channels page, an import of a repeater list file the operator downloads (Open Repeater's export formats, whichever its site offers: JSON or CSV, with the fields mapped to our memory's: frequency, offset, CTCSS or DCS, mode, name), filtered by distance from a point the operator gives (or the GPS position the app has) and by band, shown with a confirm step before anything is written, and written to the free memory slots over the link as the CSV import does. If a format's field names can't be found from the project's public docs, say so and map what's known, with a test of the parser on a made-up file. No network fetch in this item.
3. **QSL, the plan only:** a short section in the report: which of LoTW, QRZ Logbook, eQSL and Club Log take an upload from a browser page (from their published API docs, without making an account or a call), what each needs (a key, a signed file), and what the app does today (ADIF export) against what a later job would add.

## Leave alone

The fork, `firmware/`, the protocol, the store's format, `tools/swd/`. No device, no USB serial port. Another job, wefax-glue, adds a fax page in `web/` and `index.html`: add beside theirs. No code copied from other loggers; Cabrillo and ADIF from their published specs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/wl-*`.

## Checks

`node --test web/test/` any time. Don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin web-logger` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/web-logger.md`, at most 30 lines: each item with commits and tests (by name, with counts), the QSL plan (item 3), Next. Set the two coverage rows' status. Branch pushed. Hand back at most 4 lines.
