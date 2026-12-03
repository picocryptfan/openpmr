# web-logger report

Branch `web-logger` (from master 44256f6). Brief: `docs/briefs/web-logger.md`.

## 1. Contest mode in the logbook

- 7486b08: `web/contest.js`, the exchange fields (RST, serial, zone, state or province, section, a free field), five presets, serials per contest (from the contest's start), the dupe rule (per band and mode, per band, or once), the exchange text ("599 014"), ADIF fields CONTEST_ID, STX, SRX, STX_STRING, SRX_STRING in the record's `extra` (store format unchanged), Cabrillo 3.0 export. Tests: `web/test/contest.test.js`, 5.
- 65f7929: the Contest panel on the Log page (`web/contest-ui.js`), hooks `window.pmrLog` (log-ui.js) and `window.pmrCwQueue` (app.js, the CW page's send queue).

## Next

Item 2 (repeater import), then item 3 (QSL plan).
