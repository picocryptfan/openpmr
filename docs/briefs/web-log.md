# web-log: a logbook in the web app, with ADIF, and FT8 QSOs logged by themselves

Agent: pmr171-dev, Opus high (web code with tests). Call budget 32, hard: about 6 for reading, 18 for code and tests, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 14:24 UTC by the coordinator. Web only, this repository.

## Why

The coverage row "operating aids: logging, ADIF" (roadmap 65): the owner wants the radio and a phone or laptop to replace every other ham program, and every QSO needs a log that exports to ADIF for LoTW, QRZ and the rest. The radio has no log store yet (`docs/protocol.md` rows LOG_REC 0x69 and LOG_ADD 0x6B exist; no radio sends cap bit 7 today), so the log lives in the browser first.

## Read only

`docs/protocol.md` rows 0x68-0x6B and 0x97 (FT8_TX: the steps and what a finished QSO carries), `web/ft8.js` and `web/ft8-ui.js` (by function), `web/memories.js` (the CSV import and export style, how a file is offered to save), `web/app.js` (search `section`), `web/test/` for the style, `web/README.md`.

## What to do

1. **`web/log.js`** (pure, tested): a QSO record (call, date and time UTC on and off, band from frequency, frequency, mode and submode, RST sent and received, grid, name, comment, station call and grid); ADIF 3.1 export (header, `<EOH>`, fields with lengths, `<EOR>`) and import (any field order, case, unknown fields kept, a bad length refused with the line named); duplicates found by call, band, mode and time within 2 minutes. Tests: a round trip, an import from another program's style (lower case tags, extra fields, CRLF), a bad file, the band table edges (160 m to 70 cm).
2. **Store:** the log kept in the browser (IndexedDB, falling back to memory with a warning when it can't be opened), never sent anywhere by itself.
3. **FT8 and FT4:** when an FT8_TX step reaches "done" (or RR73 or 73 sent after a report both ways), add the QSO with the partner's call, grid, both reports, the dial frequency plus the audio offset, and mode FT8 or FT4 (MFSK with submode FT4, as ADIF says). One QSO per contact even if 73 repeats. Test with the demo's FT8 run if it reaches done, or a scripted sequence.
4. **UI:** a Log section: the list (newest first), add and edit a QSO by hand (time defaults to now UTC, frequency and mode from the radio when connected), delete with a confirm step on the page (no `confirm()`), ADIF export to a file and import from a file with a summary first (new, duplicate, refused).
5. **If the radio sends cap bit 7 later:** say under Next what syncing through LOG_ADD and LOG_REC would take; write no code for it.
6. **Report** `docs/reports/web-log.md`, at most 35 lines: items with commits, tests, choices made, Next. Add `log.js` to `web/README.md`.

## Leave alone

Firmware, the protocol, `web/oproto.js`, `web/link.js`, the FT8 send logic (read FT8_TX only).

## Checks

`node --test web/test/` passes with the new tests. The page loads in the demo (the test runner's page check, if `web/test` has one).

## Done when

Branch `web-log` is pushed (worktree in the start message). Hand back at most 6 lines.
