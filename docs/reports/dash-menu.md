# dash-menu: the app dashboard's menu and popups (job 4)

Branch `dash-menu` from `dash-frame` `09f43594` (#273), brief `dash-menu` (22 Dec 2026), design `docs/app-dashboard.md` § 3, § 5 and § 8. No radio, no firmware build.

## Done
- `0d7ed671` (`web/menu.js` new, `web/nav.js`, `web/index.html`, `web/test/menu.test.js` new): wider than 40rem, Menu in the bar (or F9, or Enter with no button focused) opens the menu under the bar, over the screen: an amber frame, a head, 12 tiles 4 by 3 numbered 1 to 9 (FT8 and FT4, JS8, Text modes, CW, Pictures, Spots, Satellites, Channels, Log, Settings, Radio, SWR sweep; each a view of `GROUPS`, section ids unchanged), a foot with the side list's Connect radio, Try the demo, Disconnect and Theme, and a key line. The arrows move, 1-9, Enter, F9 or a tap open a tile, Esc, F10, a tap outside or a new view close it. Hold to transmit and Space stay live beside it.
- The strip's sheets (step, Mode and Sideband, Filter, Power) are popups off a phone too: their buttons show in the strip, each opens under the strip with the same frame; F1 Power, F3 Filter, F6 Mode; the dial opens the step's. `strip.js` is unchanged: its open, Esc and tap-outside rules serve both.
- Pages: any view but the six dashboards, the front panel and the decoders (`PmrNav.isPage`, `body[data-page="on"]`) takes the area under the bar, with no strip or scope. The group's other views are in its tabs (`#nav-tabs`, shown off a phone now).
- Keys (§ 5), in the capture phase so app.js's arrows don't also tune: digits and `.` type into the dial (Enter sets it, as before), `[` and `]` step through the bar's dashboards, Esc stops transmitting first (app.js), then closes a popup (strip.js), then goes back to Radio.
- `d0f45154` (`tools/layout-check.js`): off a phone, a menu check (under the bar, inside the screen, 12 tiles, Hold to transmit uncovered, touch targets with it open) and a keys check (Esc, F9, 1, Esc back to Radio, `]`, a digit into the dial, a page under the bar with no strip); the sheets' checks now run off a phone too, as popups under the strip; the keyed check runs on Radio, since the last view (Encryption keys) is now a page with no strip.
- `eb4d6ece` (`web/index.html`): the two failures layout-check found on `d0f45154`: the menu started 1 px into the bar (the bar's border), and the group's tabs were under 44 px wide with touch ("CW" 25 px, "GPS" 32 px).

## Defaults I chose
- The side list shows off a phone only while no radio is connected (it holds Connect radio and Try the demo); once one is, the menu's foot carries its buttons. dash-frame's Menu toggle of the side list is gone.
- F2 BAND and F8 AF do nothing: the app has no band list or AF control to open (not built here; left for a later job). The design's DSP popup is not built either: NR, notch and NB stay in the Receive view's section.
- Esc goes back to Radio from any view, connected or not.
- Pages are every view but Radio, FT8, JS8, Text, CW, Pictures, the front panel and the decoders.
- The menu and its keys run only wider than 40rem; under 40rem the phone shell is unchanged.

## Tests
- `web/test` (48 files, light, under nice) on `eb4d6ece`'s web code (the same as `0d7ed671`'s but for two CSS lines): 348 of 348 pass, 7 of them new in `menu.test.js` (tiles, keys closed and open, popups, Radio as the way back, pages, a stand-in page). No test before the fix failed: these are new tests of new code.
- `tools/layout-check.js` full run on `d0f45154` (load about 31, a merge check running): 280 cases in 20 views, 62 new failures, all of two kinds fixed in `eb4d6ece` (menu 1 px into the bar, 10; tab widths under touch, 52), plus the 4 known front-panel ones on a phone. Every key, popup and page check passed. The re-run on `eb4d6ece` had printed nothing after its 540 s timeout (load about 31) and was still running at hand-back; I stopped it, so its result is not known. Command: `nice timeout 900 node tools/layout-check.js` in the worktree.
- `tools/web-smoke.js` once on `eb4d6ece`: 1 failure, the known Settings count (68 settings, the check expects 48; brief: fails on master until #272).

## Job 2 (`dash-screen`)
- Its branch had changed only a report line and two lines of `web/index.html` when I looked. My CSS is one block at the end of the style sheet, my markup is inside `#dash` and one script tag; the menu sits under the bar, over the strip's area, at z-index 7 (the strip is 5). If the screen replaces `#strip`, keep `.sheet-btns` and the `sheet-*` ids, or move them, since the popups and F1, F3, F6 use them.

## Docs made out of date
- `docs/app-dashboard.md` § 8's table still lists the side list and the sheets as today's.

## Next
- Re-run layout-check on `eb4d6ece` (command above) when the load allows; then review.
