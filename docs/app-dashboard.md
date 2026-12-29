# The app as a dashboard

Design for brief `app-dashboard`, 21 Dec 2026, on master `68c7a0ff`. Docs and mock-ups only; nothing in `web/` changed. The owner, 21 Dec 2026, about 17:00 UTC: "Basically I want the app to be more like a dashboard. Almost like a cleaner and better version of the radios screen. With the radio buttons clearly displayed. Decoder pages open dashboards like js8tactical or wsjtx. It should be easy to use on a PC using a mouse but very accesible for tablet devices. So instead of scrolling down like a webpage I want it all to fit on the screen or open a different page for each decoder or digital mode. Or a button press on the virtual screen opens the menu similar to how it works on the radio." About 17:05 UTC the owner narrowed it: "we won't worry about the phone app yet", so this covers the PC (mouse) and the tablet (touch); the phone is one later item in §8.

## 1. The frame

- One bar across the top of every page: Radio, FT8, JS8, Text, CW, Pictures, then Menu; the link and control line; UTC; and transmit at the right end.
- The way back is Radio, first in the bar, in the same place on every page. Each dashboard keeps an address, so the browser's back and a reload work as they do today.
- Transmit is one button, always at the right end of the bar. Idle it reads "Hold to transmit" (Space). While anything sends it fills red and names the source: "Sending FT8. Stop" (Esc). It is the one stop for PTT, FT8, JS8, the CW queue, SSTV, TUNE and A-CALL, as the nav design's job 5 planned; the dashboards' own stop buttons go.
- The page never scrolls. The body is the window's height; lists (decodes, traffic, settings rows, channels, the log) scroll inside their own box.
- Landscape (60rem and wider) and portrait layouts, by orientation. Every button, field and list row is at least 44 px; with a mouse (`pointer: fine`) list rows tighten to 30 px so more decodes fit.

## 2. Radio, the main dashboard

`docs/design/app-dashboard/dashboard.html`. The radio's own screen (`docs/screen-plan.md` §1), larger and cleaner, between the radio's keys.

- Status line, as the radio's rows 0-15: mode, VFO, filter, AGC, NR, NB, RIT, PA, tuner, battery. Each is a button that opens its popup (mode list, filter, power), so a tap on the virtual screen does what the matching key does.
- The frequency, its last three digits smaller; under it VFO B, step and split. The wheel or a drag over a digit tunes that digit; typed digits and Enter set it, as the radio's keypad and MENU do (`docs/stock-firmware.md:45`).
- S-meter in S units with the S9 mark and dBm beside it; while keyed, Forward and SWR take its place. Whether the app has S units yet: not checked (the nav design gave them to review job 11).
- Spectrum and waterfall fill the rest, passband shaded, click to tune, drag to move; spot marks stay. A key line at the foot says what the knob and keys do now, as the radio's rows 228-239.
- The keys, drawn as the PMR-171's front panel (`docs/hardware-reference.md` § Front panel, on #81's branch): 15 left of the screen (Power, BAND, SPLIT, 1-9, PTT, 0, `.`), 15 right (AF, RF, R/X, MODE, up, TUNE, left, MENU, right, A/B, down, NR, DSP, PA, BW), the knob at the upper right beside R/X. Each key shows its printed label and, where the radio has one, its state (BAND 20 m, PA 5 W, BW 2.7k).
- The layout comes from #81's table keyed by model id and board variant (`web/settings.js` `PANELS`, `panelFor`; the PMR-171 is 6/0). The TBR-119 and Q900 get rows of their own; a model with no row shows the screen without keys and a line naming the model and board.
- Keys with no KEY id yet (SPLIT, R/X, DSP, A/B, `.`, Power, NR, TUNE: #81's report) are drawn dashed, with the reason on hover; they act once the firmware gives them an id. PTT holds to transmit through the same code as the bar's button (`#ptt`, its refusals and release rules). TUNE, once it has an id, goes through the same TX checks and shows in the one stop. Keys 1-4 and PA take a short press only from the app, as #81 has it.
- Power (the owner, 21 Dec 2026: yes): the app sends only the short press (the meter cycle), never the hold that switches the radio off, since nothing over USB switches it back on.
- The knob turns by a drag around it (or up and down, easier on a tablet), the wheel over it, or the arrow keys; a tap on its cap is the knob press. It is drawn with a knurled rim and a finger dimple that turns as you tune: the one human touch here.
- Portrait: the screen on top, the two key blocks side by side under it, the knob with the right block.

## 3. The menu and popups

`menu.html`. MENU (the key, F9 or Enter, or Menu in the bar) opens the menu over the screen, under its status line, as the radio's popups look (`screen-plan.md` §3a): amber frame, a head, a key line. Its body is the radio's app launcher (`screen-plan.md` §4): 13 tiles, four across, the first nine numbered 1 to 9: FT8 and FT4, JS8, Text modes, CW, Pictures, Spots, Satellites, Channels, Log, then WSPR, Settings, Radio (link, update, GPS, encryption keys) and SWR sweep. The knob or arrows move; the knob press, MENU or a tap opens; 1-9 open a tile; Esc or MENU held closes. The keys and transmit stay live beside it.
MODE, BW, PA, DSP and BAND open their own popups the same way (mode list, filter, power, NR and notch and NB, band list), in place of today's strip sheets. Pages opened from the menu (Settings, Channels, Log, Radio, Spots, Satellites, SWR sweep) take the area under the bar, as Settings takes the radio's whole screen (`screen-plan.md` §4a); `settings.html` shows Settings › Display.

## 4. Mode dashboards

On every page the band on top has the frequency, mode, filter, power, signal (Forward and SWR while sending) and Hold to transmit; the bar below has the pages. A mode's page has its boxes and, at its foot, an audio waterfall from 0 to 3000 Hz that Taller makes higher. On a phone FT8 and JS8 have that waterfall on top, then the list. `docs/reports/look-frame.md` says where each control is.
- FT8 and FT4: one list of every decode, newest on top, with distance and bearing, and a line between periods. CQ and calls to you carry a word in a frame. Under it: band, decoder, Set clock, Compact, Clear. Beside it the station you picked, with what went both ways, or everything at the RX offset and the calls to you; then the six messages as keys, each with Now, and auto sequence, hold TX frequency, slot, Enable TX and Log QSO. Calls, grids and the TX offset are in a part that opens. The slot timer is in the band. A tap on a decode picks its station and sends nothing. On the waterfall a click sets RX, a right-click or long press sets TX.
- JS8, after our JS8-Tactical design (`docs/design/js8-tactical.md`): the stations heard (call, status, SNR, grid, distance, bearing, last heard); beside them the traffic with tabs for all, each group, each #tag and band activity, incomplete messages marked with Ask again (`AGN?`); then To, the message and Send, a row of keys (CQ, Heartbeat, SNR?, Check-in, SITREP, Position, Clear), Send as per group (§3 there), and Auto replies, off by default and shown as AUTO while on. Forms, watches and the map join as tabs through that design's jobs. JS8Call's own layout was not checked.
- Text (not mocked): RTTY, PSK, Olivia, Contestia, NBEMS, NavTex, DSC, Hell and APRS on one dashboard with a mode switch: decoded text newest at the foot, the decoder's state (WPM or baud, SNR, AFC, squelch, as `screen-plan.md` §2), a send line with macros; APRS adds a station list.
- CW (not mocked): decoded text, the send queue and presets, the keyer, Koch practice as a tab. Pictures (not mocked): SSTV and weather fax, the picture coming in, the gallery, send.

## 5. Keyboard

Today's keys stay (`web/app.js:455-478`) with the same guard for text fields. Digits type a frequency and Enter sets it; F1 PA, F2 BAND, F3 BW, F6 MODE, F8 AF, F9 MENU, F10 MENU held, as the stock's USB keyboard (`docs/stock-firmware.md:35`); `[` and `]` step through the dashboards. The nav design's 1-6 group keys go, since the digits belong to the keypad. Esc stops transmitting first, then closes a popup, then goes back to Radio.

## 6. What I took from the studied apps

| App | Taken | Why |
|---|---|---|
| WSJT-X | Band activity beside RX frequency; Tx1-Tx6 with Next and Now; auto sequence; Enable TX apart from the stop | FT8 operators already read that layout |
| JS8-Tactical (via `docs/design/js8-tactical.md`) | Traffic by station, group and #tag; incomplete marks with a resend; Send as per group; AUTO shown | Its features, in our screens |
| CommStat, JS8Spotter (`docs/js8-tools.md`) | Status colours in Heard; watches as a later tab | Group status at a glance |
| X6100 and X6200 open firmware (`docs/reports/x6200-research.md` §3) | Their browser pages split the radio's mirror (`/remote`) from the scope page (`/panel`); here they are one Radio dashboard | One place to run the radio |
| POTACAT (`docs/reports/potacat.md`) | TX safety stays in the radio; spot marks and one-click tune | A dropped tab or cable still unkeys |
| AetherSDR (the 9 Dec app research) | One stop for whatever keyed; RX and TX markers on the waterfall | One answer to "how do I stop it" |
| ShackPilot, Aurora (the 9 Dec app research) | The modes run in the app with a plain stop button | No WSJT-X or fldigi needed |
| Ham2K Power Logger (the 9 Dec app research) | Not taken: user-arranged dashboards | Fixed layouts that look like the radio come first |

## 7. Where I went against the owner's words

- "a different page for each decoder or digital mode": the nine text modes share one Text dashboard with a switch, since they share one layout; nine pages would be nine copies of it. FT8 and FT4, JS8, CW and Pictures get their own.
- "all to fit on the screen": the page fits; long lists scroll inside their box, since a log of 500 QSOs can't fit.
- "the radio buttons clearly displayed": on Radio only. The mode dashboards give the room to their boxes, keep the radio line on top and the menu one press away; the keyboard keys still work there.
- Transmit sits at the right end of the bar, not where PTT is on the panel (lower left), so it is in the same place on every page; the panel's PTT key works too.

## 8. Today's nav shell, and the build plan

| Today (`web/`) | Becomes |
|---|---|
| Views, addresses, `GROUPS` (`nav.js:10-51`) | Stay; the groups become the menu's tiles; section ids unchanged |
| Side list (`index.html:353-362`; CSS `:234-247`) | Goes in landscape: the bar and the menu |
| Strip (`index.html:309-352`; CSS from `:80`) | Splits: dial and meters into the screen; the sheets (`:316-340`) become popups; `#ptt` and `#ptt-why` (`:349-350`) move to the bar |
| Scope column (`index.html:364-370`; CSS `:238`) | Moves into the screen, sized to its box |
| Operate › Front panel (`index.html:529-536`) | Moves around the screen, from #81's `PANELS` |
| View tabs (`index.html:400`; CSS `:267-269`); the 64rem layout (`:249`) | Go in landscape |
| Bottom bar (`index.html:1077`), `PHONE_TABS`, `SCOPE_ON_PHONE` (`nav.js:40-47`) | Stay under 40rem until the phone job |
| `#ft8-stop` (`index.html:570`), `#js8-stop` (`:594`) | Go, for the one stop |
| Notices (`index.html:373-399`) | One line under the bar while one shows |
| Colour tokens (`:9-30`), the demo, capability hiding, the PTT code | Stay |

Jobs, each Opus high, 40-60 calls, no radio, first first:
1. `dash-frame`: the bar with transmit at its right end, the landscape and portrait frames, today's views placed in them unchanged, the phone shell kept under 40rem; `tools/layout-check.js` at the four sizes with touch emulated on the tablet sizes (as this job's fit check). Tests: no page scroll, transmit in view, targets 44 px under a coarse pointer.
2. `dash-screen`: the virtual screen: status line buttons, the dial by digit, VFO B, step, the S-meter, Forward and SWR while keyed, the scope moved in.
3. `dash-panel`: the keys from `PANELS` (after #81 and #99 merge), captions, dashed keys, the knob by drag, wheel and keys, PTT on the `#ptt` path.
4. `dash-menu`: MENU and the popups in place of the sheets, the pages under the bar, Radio as the way back, the keyboard map of §5 (folds in the nav design's `nav-keys`).
5. `nav-stop`: the nav design's job 5, not on master (`git log` has no such merge): one stop in the bar for every kind of sending.
6. `dash-ft8`, 7. `dash-js8` (the JS8-Tactical jobs fill its tabs), 8. `dash-text`, 9. `dash-cw-pictures`.
10. Later, not designed: the phone, as a tablet mode and a phone mode.
The nav design's `nav-station` and `nav-text` stand as they are.

## 9. Mock-ups and fit check

`docs/design/app-dashboard/`: `dashboard.html`, `menu.html`, `ft8.html`, `js8.html`, `settings.html`. Each is one file with its CSS inline and the tokens of `web/index.html:9-30`. The data is made up: calls with a Q prefix (never issued), the grids AA00, JJ00 and RR99, made-up readings and setting values. The setting names and the Display group's line are the firmware's (`firmware/settings/settings.c:641-656` and its Display rows).
Each page was shot in headless Chromium at 1366x768 and 1920x1080 with a mouse, and 1280x800 and 820x1180 with touch emulated (`pointer: coarse` confirmed in each), light and dark: 40 shots, kept outside the repository. The check counts page scrolling, elements past the window's edge outside a scroll box, boxes scrolling sideways, targets under 44 px, and transmit in view.
- 40 of 40: no page scroll, 0 elements off screen, 0 boxes scrolling sideways, transmit in view.
- Targets under 44 px with touch: 0 in all 20 touch shots (48 on Radio, 60 with the menu, 55 on FT8, 33 on JS8, 37 on Settings).
- Not checked: large text (24 px default), a real tablet, and 1366x768 at 150% zoom.
