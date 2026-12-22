# dash-ft8: the FT8 and FT4 dashboard (app dashboard, job 6)

Brief `dash-ft8`, 22 Dec 2026. Branch `dash-ft8` from `dash-frame` (#273). No radio, no firmware build. Design: `docs/app-dashboard.md` § 4 and `docs/design/app-dashboard/ft8.html`.

## Done

| Commit | What |
|---|---|
| `a8261dea` | `web/ft8-ui.js` rewritten as the dashboard; `#ft8` in `web/index.html` rebuilt, its CSS in a block of its own (`dash-ft8:`); the old table's rules gone; `tools/web-smoke.js` reads `#ft8-act .dec` in place of `#ft8-table tbody tr`; new `web/test/ft8-dash.test.js` |
| `119be322` | The Make button's title says what it makes |
| `17ce3d97` | `web/README.md` and `docs/manual/08-the-app.md`: the FT8 lines follow the page (docs only) |

No change to `web/ft8.js`, the protocol, the demo or the firmware.

- Radio line: frequency, radio mode and decode mode, signal in dBm (Power and SWR while the run is sending), band (FT8 or FT4 dial frequency by band; picking one sets the dial, and USB unless the radio is in USB or FT8 already; needs control), decode mode, slot timer (1st or 2nd, seconds, a bar; red with "sending TxN"), Set clock, Clear lists.
- Band activity: every decode, each period marked ("12:00:00, 1st"), newest at the foot; a list at its foot stays there.
- RX frequency: decodes within 50 Hz of the RX offset, calls to you, and your own sends (red, "TX" in the dB column), in arrival order, the last 200.
- Calls to you: amber fill and the words "to you"; CQ lines green (their text starts with CQ).
- Send: my call and grid with Save (FT8_STATION as before), DX call and grid, Make, Tx1-Tx6 (WSJT-X's six), each with Next (a radio) and Now, Auto sequence, Hold TX frequency, Slot, TX offset, Enable TX, Log QSO.
- Waterfall: 0-3000 Hz of audio above the dial (below it in LSB), cut from the radio's spectrum frames; a click sets RX, a right-click or a 500 ms long press sets TX; RX and TX markers.
- Layout: off a phone the FT8 view takes the space under the bar (strip and scope column hidden; Menu still shows the side list); landscape "rline / act rx send / waterfall", portrait "rline / act rx / send / waterfall", as the mock-up. Under 40rem one column, the phone shell unchanged.

## Defaults I chose
- Next starts at Tx6. Auto sequence on, Hold TX frequency off.
- A tap on a decode sets the DX, fills Tx1-Tx6, sets RX (and TX unless held) and Next. With Auto sequence on, a tap on a CQ or a call (kinds 1 and 2) sends FT8_SEND ANSWER at once, as today's Answer button did; other lines send nothing.
- Enable TX: with Auto sequence, Next Tx6 sends CQ and Next Tx1 sends ANSWER (the radio runs the exchange); otherwise it sends the Next message once (TEXT). Now sends that message once and makes it Next. A press while a run is going says "Already sending: Stop sending ends it" and sends nothing: Enable TX does not stop (the brief: no stop of our own).
- A reply to you from the DX (or anyone, with no DX set) moves Next when Auto sequence is on: call or grid to Tx2, report to Tx3, R-report to Tx4, RRR or RR73 to Tx5, 73 to Tx6. The page only shows this; the radio's run does the sequencing.
- The report in Tx2 and Tx3 is the DX's SNR, -10 when none is known.
- Log QSO calls `pmrLog.fromSpot` with the DX call, the dial frequency and FT8 or FT4, and opens `#log/log`. The DX grid is not passed: `fromSpot` takes none.
- `#ft8-stop` stays: removing it is job 5's (`nav-stop`).

## Band frequencies
FT8 and FT4 dial frequencies are WSJT-X's default list as I know it; only FT4 40 m 7.0475 MHz is checked here (`docs/reports/rx-trials-1.md`). The rest were not checked against WSJT-X's source in this job. 160 m, 60 m and 2 m have no FT4 entry.

## Tests (on `17ce3d97`, the last code commit; node v26.12.0)
- `web/test/ft8-dash.test.js`, new: 3 of 3. Band activity holds every decode the demo sent, periods marked, newest at the foot; CQ and to-you marks match the text; RX frequency holds exactly the lines within 50 Hz or to X1DEMO; Tx1-Tx6 from a tapped CQ; no send from a tap without Auto sequence; Now, Next with Enable TX (TEXT, CQ run), a tap answering with Auto sequence, your send red in RX frequency, Log QSO; the waterfall's 0-3000 Hz cut and its click and right-click.
- The web tests that read `index.html` or FT8 (12 files, ft8-dash included): 96 of 96.
- Not run: `tools/layout-check.js` and `tools/web-smoke.js`. They are heavy and a merge check was running (`pgrep -f '[t]ools/merge-check.sh'` found 5 processes). Their commands are under Next. The fit at the four sizes is therefore not known.

## Docs made out of date
- `docs/app-dashboard.md` § 8 still lists `#ft8-stop` as going: job 5's.

## Next
1. Coordinator: `timeout 480 node tools/layout-check.js` from the worktree (the four sizes plus the phone), then `node tools/web-smoke.js <outdir>`; a new FT8 failure in either is this job's to fix.
2. After job 5 merges: Enable TX's "Stop sending ends it" names the bar's stop instead.

- **Band list checked (dash-ft8-2).** The FT8 page's band menu and the spots page's tune-to-dial now share one table, `DIALS` in `web/ft8.js`, set from WSJT-X's default list (`models/FrequencyList.cpp`, commit 2e3c37d7): spots.js's 80 m FT4 went from 3575.5 to 3575 and the 2 m FT4 is 144170 (the menu had none). 60 m 5357 is kept with a comment: it is not in WSJT-X's defaults and is not checked, kept so the page still offers the common FT8 frequency there. Not added: FT4 3568 (region 3), FT8 50323, FT8 70154 (region 1): no region setting on the page. Test: `web/test/spots.test.js` (the two lists agree and match the values above); 30 tests pass in spots, ft8-dash, ft8 and activations.
