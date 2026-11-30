# web-log report

Branch `web-log`. Brief `docs/briefs/web-log.md`. Web only; firmware, protocol, oproto.js, link.js and the FT8 send logic untouched.

## Items
1. `web/log.js`: records, band table, ADIF 3.1 export and import, duplicates: 184ee55 (first job).
2. Store: IndexedDB `pmr171-log`, memory with a warning shown on the page when it can't open: 184ee55.
3. FT8 and FT4: `Ft8Tracker` (184ee55) wired in `web/log-ui.js` (1e0d72e): FT8_LIST decodes feed it, each FT8_TX push goes in with the dial (the session's `rx_hz`) and the last FT8_STATE mode. Test against the demo radio: a CQ run logs X7DEMO once at done, an answer logs X2TEST once at 73, not again at done.
4. UI: the Log section in `web/index.html` (1e0d72e): list newest first, New QSO (now UTC, frequency and mode from the radio when connected), Edit, Delete with a confirm step on the page, Export ADIF (`log-YYYY-MM-DD.adi`), Import ADIF with a summary first (new, duplicates, refused).
5. Cap bit 7: see Next; no code.
6. This report; `web/README.md` lists log.js and log-ui.js: 24c5a4a.

## Tests
`node --test web/test/` on 1e0d72e: 66 tests, 66 pass. The new demo-run test failed first on `s.state` being null (the test had not read the state as app.js does at connect), then on the grid: the test answered "CQ X2TEST EM12" but the demo's decodes have X2TEST in JO22, and the tracker takes the grid heard last. Both were test mistakes, fixed in the test.
Page check: `web/test` has no page-load runner; `node --check web/log-ui.js` passes. Not loaded in a browser by this job.

## Choices made
- My call and grid in the form are remembered in localStorage (`pmr171-log-station`), filled on New QSO.
- Time off is optional; earlier than time on means past midnight UTC, so the next day.
- A frequency outside ADIF's band table is refused in the form; with no frequency, an edited record keeps its band.
- Import adds only the new records; duplicates are left out and named in the count. Refused reasons show 20 at most.
- Saving a hand entry that matches a record (call, band, mode, 2 minutes) asks on the page first. FT8 auto-logs skip that check: the tracker already logs once per contact.
- Auto-logged QSOs take the grid last heard from the partner in the decodes, not the grid in the answered text.
- The Log section is always shown: it works with no radio connected.

## Next
- Load the page in a browser (demo) and run a CQ and an answer: the list should show both, each once.
- Cap bit 7 (LOG_REC 0x69, LOG_ADD 0x6B), when a radio sends it: on connect read the radio's records page by page with LOG_REC, map each to a record (field sizes from `docs/protocol.md` rows 0x68-0x6B, not read by this job), merge with `dupOf` so a QSO already here is not added twice, and send the browser's records the radio lacks with LOG_ADD, one request each, marking them synced in the store (a `synced` flag on the record). Decide which side wins on an edit, and whether a delete here deletes on the radio (the protocol rows would need a delete). FT8 QSOs the radio logs itself would then come in through LOG_REC, so the tracker would stand down when the cap is set.
