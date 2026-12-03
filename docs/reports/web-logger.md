# web-logger report

Branch `web-logger` from master 44256f6. Brief: `docs/briefs/web-logger.md`. Fork, firmware, protocol and store format unchanged. Nothing run in a browser or on the radio.

## 1. Contest mode in the logbook (coverage 82)
- 7486b08 `web/contest.js`: exchange fields (RST, serial, zone, state or province, section, free), 5 presets, serials per contest counted from its start (not reused after a delete), dupe rule per band and mode, per band or once, exchange text ("599 014", "59 014" on voice), Cabrillo 3.0 export (kHz below 30 MHz, band designators above). Contest QSOs are log records with ADIF CONTEST_ID, STX, SRX, STX_STRING, SRX_STRING in `extra`, so ADIF export and import keep them. Tests `web/test/contest.test.js` 5: dupe rule, serials, exchange and checks, ADIF round trip, Cabrillo lines.
- 65f7929 Contest panel on the Log page (`web/contest-ui.js`): setup, entry line with the dupe check as the call is typed, Send exchange through the CW page's queue (`window.pmrCwQueue`, app.js) or shown to read out, dupes confirmed before logging, Cabrillo header form and export. `window.pmrLog` hook in log-ui.js.
- Defaults: RST 599 (59 on voice and FM); dupes per band and mode; contest kept in localStorage `pmr171-contest`.

## 2. Repeater directory import (coverage 47, row "repeater directory import")
- 7291b67 `web/repeaters.js`: Open Repeater's export column names were not found in the project's docs (no network in this job), so columns are matched by name from alias lists (frequency or output or downlink, input or uplink, offset, CTCSS, TSQ, DCS, mode, call, city, latitude, longitude, colour code, status), JSON, GeoJSON or CSV; units told apart by size. Filters by distance from a point and by band, nearest first, into free slots; skips off-air, modes the radio lacks (D-STAR, Fusion), tones outside its table, repeaters already in a channel. Tests `web/test/repeaters.test.js` 3 on made-up files.
- ffec6d4 Channels page: "Import repeater list", point typed or the radio's GPS fix, km and band filters, the page's confirm step, then the usual write (needs control). `window.pmrChannels` hook in app.js.
- Defaults: within 50 km, 2 m and 70 cm.

## 3. QSL upload, the plan (from what is known of their published API docs; not checked against the sites in this job, no network)
- LoTW: takes only a file signed with the operator's ARRL callsign certificate (TQSL's .tq8); upload through its web form or TQSL. A browser page could sign with WebCrypto from an imported .p12; the upload stays a form the operator submits. Largest job.
- QRZ Logbook: HTTP POST API with the logbook's API key (in the operator's QRZ logbook settings; whether a subscription is needed is to be checked), one ADIF record per INSERT. Cross-site calls likely blocked: through the companion app's fetch (`docs/app-design.md` CORS fallback).
- eQSL: ADIF upload by HTTP POST with the eQSL user name and password; no signing. Same CORS question.
- Club Log: realtime and bulk ADIF upload with the operator's email, an application password and callsign, plus a per-program API key from Club Log, which must not ship in public code: needs the owner to request one. Same CORS question.
- Today: ADIF export, uploaded by hand on each site. A later job: QRZ and eQSL upload of new QSOs (key or password kept in the browser), then Club Log once a key exists, then LoTW signing.

## Tests
`node --test web/test/`: 128 pass, 0 fail on ffec6d4 (contest 5, repeaters 3 new).

## Next
- Run both pages in a browser with the demo radio; check Send exchange keys the radio (needs the owner for TX).
- Check Open Repeater's export column names against its site and add any missing aliases with a test.
- QSL upload, item 3's later job.
