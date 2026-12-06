# settings-design-1: report

Done 6 Dec 2026, branch `settings-design`, design `docs/settings-app.md` (commit 65e5898b, 122 lines). No code, no builds, no device.

- Decides: 11 groups (Display, Sound, Transmit, Receive, Modes, Scan, Position and time, Links, Radio, Crypt and hopping, System), about 130 settings in about 60 table rows; UHSDR's unused items dropped by family (one line each, not one per item: 200-odd items would not fit 150 lines). TX lock off and TX range Filters by default, unchanged.
- Screens: group list 8 rows of 24 px (`P171_FONT_17B`), group page 8 rows of 20 px (`P171_FONT_16`) and 3 help lines; edit applies as it steps, press keeps, hold undoes; the store's 10 s autosave, nothing written on leaving.
- One table in `firmware/settings/` feeds the radio's pages and the link: menuwalk walks it, stable ids 0x4000 + store id, capability bit 29, kind 6 text, new SET_DESC 0x87/0x88 and SET_TEXT 0x89; `web/settings.js` `PAGES` goes.
- Size: table about 17 KB in `.bank2_ro.settings` (22,572 B free); code about 10 KB in bank 1, where the layout check's 64 KB floor leaves 2,236 B, so each job pays by removing the UHSDR menu entries it replaces (estimates, not measured).
- Jobs: 1 `settings-table`, 2 `settings-link`, 3 `settings-move`, 4 `menu-out` (hold MENU, then 0 goes).
- Questions (§7): the bank-1 floor, calibration read only, a reset action, Koch and beacon, transverter offsets, the tile's name.
- To check later: what "RX Filter Model" sets, which rows need a restart (GPS, USB audio, RS-232), whether a save writes only changed values.
- Next: the coordinator reads §7 to the owner, then briefs job 1.
