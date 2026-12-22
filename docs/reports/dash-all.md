# dash-all: do the dashboard pull requests combine on dash-frame?

Branch `dash-all` from `dash-frame` (#273, 09f43594). 22 Dec 2026, 04:04 UTC. No radio, no firmware build.
State (updated 22 Dec 2026, 04:13 UTC, job dash-all-2): all seven merged; web tests 391/391 at f24b0746; layout-check and web-smoke not run: a merge check was running (Not run).

## Merges (merge commits, in the brief's order)
1. `15ba5cd4` dash-screen (#274): no conflicts. It sits on 0f03bf9d, two dash-frame commits back.
2. `36c0eca3` dash-menu (#275): `tools/layout-check.js`, both add a check after `KEYED`: kept both (`SCREEN`, then `MENU(step)`), each closed by its own `})()`;. Call sites and `web/index.html` auto-merged.
3. `519c13ca` nav-stop (#276): no conflicts.
4. `1fdb9ab1` dash-ft8 (#278): `web/ft8-ui.js` (3 hunks), `web/index.html` (2). The panel is dash-ft8's, the stop
   nav-stop's, as `docs/app-dashboard.md` § 1 and § 8 say (`#ft8-stop` goes) and dash-ft8's report expects (item 30):
   - `#ft8-stop` dropped from the HTML, its grid area (`"tx stop"` now `"tx tx"`) and `ready()`. Its handler moved,
     unchanged but for the wrapper, into `pmrTxStop.source('ft8', ...)` with nav-stop's `if (!session) return;`.
     dash-ft8's `showTx` reports to the hub (`'FT4'` or `'FT8'`) in place of the `on` class; `closed()` is dash-ft8's
     plus `report('ft8', false)`. "Stop sending ends it." now reads "the transmit button (Esc) stops it." (its step 2).
   - CSS block before `</style>`: both sides kept (dash-menu's, then dash-ft8's).
   - `web/test/ft8-dash.test.js` (fix for the combination, dash-ft8's): its stand-in page loads `txstop.js` before
     `ft8-ui.js`; its 4 clicks on `#ft8-stop` are now `window.pmrTxStop.stop()`. Assertions unchanged.
5. `a8ad3f31` dash-js8 (#279): `web/js8-ui.js` (3), `web/index.html` (2), `docs/manual/08-the-app.md` (1).
   - As FT8: `#js8-stop` gone (HTML, both CSS rules, grid area, `.disabled` line), its handler in
     `pmrTxStop.source('js8', ...)`, dash-js8's `showTx` reports to the hub; nav-stop's old `showTx` and `enable()`
     dropped for dash-js8's (`closed()`'s `report('js8', false)` auto-merged). CSS: both kept. Manual: dash-ft8's FT8
     line and dash-js8's JS8 line.
   - `web/test/js8-dash.test.js` (dash-js8's): loads `txstop.js` first; its 2 `#js8-stop` clicks are the hub's stop.
6. `451b90d4` dash-text (#280): `web/index.html` (1), `docs/manual/08-the-app.md` (1).
   - CSS: both blocks kept. Fix found here: 1fdb9ab1 and a8ad3f31 had left two `@media` blocks open (dash-menu's
     `pointer: coarse` before dash-ft8's block, dash-ft8's portrait one before dash-js8's), so FT8's rules sat inside
     the coarse query and JS8's inside FT8's portrait one: the style sheet had 545 `{` to 543 `}`. Each block is now
     closed before the next starts (596 to 596).
   - Manual: dash-ft8's FT8 line, dash-js8's JS8 line, dash-text's Text modes line, then "SSTV pictures and weather
     fax views." (the old Olivia-to-APRS line is covered by Text modes).
   - `web/test/text-dash.test.js`: its stand-in page loads `txstop.js` first (nav-stop's `decoders-ui.js` calls
     `pmrTxStop.source('text', ...)`). Before it, 5 of its tests failed with `pmrTxStop` undefined (375/380).
7. `f24b0746` dash-cw-pictures (#282): `web/app.js` (1), `web/nav.js` (1), `web/index.html` (2).
   - CW's stop: nav-stop's `txHub.source('cw', ...)` in `app.js` and the dropped `#cw-clear` auto-merged; nothing on
     the CW page stops on its own. Presets queue at a press through `pmrCwQueue` (238adc6a, as on master).
   - `app.js`: nav-stop's `.on('tuner', ...)` kept; `.on('text', cwText)` dropped (cw-ui.js listens now).
   - `nav.js`: dash-text's Text modes view, dash-cw-pictures' Pictures view (`pic`, `sstv`, `wefax`).
   - `index.html`: CSS both blocks, each closed (652 to 652); SSTV is dash-cw-pictures' layout without `#sstv-stop` (the hub's since nav-stop; `txstop.test.js` checks it is gone).
   - `web/test/pictures-dash.test.js`: loads `txstop.js` first (`sstv-ui.js` calls the hub). Before it, 2 failed (389/391).

## Tests (`node --test web/test/`)
dash-frame: not counted (that run's output was not captured). 15ba5cd4: 350 pass. 36c0eca3: 357. 519c13ca: 366.
1fdb9ab1: 370. a8ad3f31: 375 pass, 0 fail. 451b90d4: 380 pass. f24b0746: 391 pass, 0 fail.
The last two ran on the staged merge, the tree each commit holds (git status empty after each). The two tests' edits went in with each resolution, so no failing run was seen: without them the stand-in pages had no `window.pmrTxStop` and no `#ft8-stop` or `#js8-stop` handler.

## Merge order for the real pull requests
#273, then #274 (merge master in; none expected), #275 (layout-check: keep both, as 36c0eca3), #276 (none seen),
#278 (the stop move of 1fdb9ab1, and close dash-menu's coarse `@media` block before dash-ft8's CSS, as 451b90d4),
#279 (the stop move of a8ad3f31, the manual, and close dash-ft8's portrait block before dash-js8's CSS),
#280 (both CSS blocks, closed; the manual's four lines; text-dash.test.js loads txstop.js),
#282 (both CSS blocks, closed; `#sstv-stop` out of its SSTV layout; app.js keeps the tuner report and drops
`cwText`; nav.js as f24b0746; pictures-dash.test.js loads txstop.js). `git rerere` recorded every resolution here.

## The fixes on the real branches (dash-fixups, 22 Dec 2026)
Each branch merged the one before it in the order (a merge commit, pushed fast-forward), its tree set to dash-all's
resolution of the same two inputs, with the open `@media` blocks closed. Each pull request now holds the ones before it.
- #274 dash-screen: nothing (13c9dac8).
- #275 dash-menu: merged dash-screen, `439884ac` (tree = 36c0eca3). Web 357/357.
- #276 nav-stop: merged dash-menu, `9dbd062e` (tree = 519c13ca). Web 366/366.
- #278 dash-ft8: merged nav-stop, `2902d235` (1fdb9ab1, the coarse block closed: 454 to 454). Web 370/370.
- #279 dash-js8: merged dash-ft8, `16415a72` (a8ad3f31, both blocks closed: 546 to 546). Web 375/375.
- #280 dash-text: merged dash-js8, `38be70af` (451b90d4 less this report). Web not rerun: a merge check was running.
- #282 dash-cw-pictures: merged dash-text, `256694eb` (f24b0746 less this report). Web not rerun, as #280.
Test merge (`git merge-tree`) of the seven into dash-frame 09f43594 in order: no conflicts; the end tree is f24b0746's but for this report.

## Not run (hand back), and next
- `cd ~/Work/pmr171-wt/dash-all && timeout 480 node tools/layout-check.js` and `cd ~/Work/pmr171-wt/dash-all && node tools/web-smoke.js ~/.local/state/openpmr/jobs/dash-all/smoke`
- Next, the coordinator: run the two commands above on f24b0746 when no merge check runs; then the real pull requests in the order above.

## Review round 1 (dash-review-1, 22 Dec 2026)
- #276 (nav-stop e2fd268b): Esc stops from any box (capture-phase handler in txstop.js `keys`); a stop shows "Stopped" only once its source reports its end, else "Stop sent to X, waiting for the radio." then, after 3 s (CONFIRM_MS, a default chosen here), "not confirmed: check the radio", and the button stays red; a stop that returns anything but true fails; a link close before a confirmation says so. Space or Enter on the stop button only stops; the page's Space keys PTT only with no button, key (role or tabindex), link or form control focused (`spaceKeys`, also the front panel job's find). Web tests 369 of 369 on e2fd268b; the 8 changed or new txstop tests fail on the old code.
- #278 (dash-ft8 2554e7f1 merge, ab06700c): question 39, yes: a tap on a decode only fills in the call and reply, Auto sequence starts off. 2 FT8 tests fail on the old code; web tests 373 of 373 on the merge.
- #279 (dash-js8 583eb96a merge, 181a0223): Ask again only fills in To and AGN?, Send sends it; the one stop also turns automatic replies off (hub `also`), whether or not JS8 is sending. 2 JS8 tests fail on the old code; web tests 379 of 379 on 181a0223.
- Not done (Aram's medium items, follow-ups): Olivia and RTTY/PSK still report off from their own queue, not TEXT_STATE (item 4); the CW clear still needs control (item 5). Not known: whether the firmware answers JS8 or SSTV stop with a JS8_TX or SSTV_TX at once (the demo does).
- Next (round 1; dash-cw-pictures has since merged dash-text, 56adb6fe): merge dash-js8 into dash-text, then dash-text into dash-cw-pictures, web tests on each, push; check the manual's Auto sequence and Ask again lines.
- Follow-ups (dash-panel-2, 22 Dec 2026): #285 dash-panel merged dash-cw-pictures (35d926bc) and its settings table was made again (bae95fef); items 4 and 5 and the manual's Auto sequence, Ask again and stop lines are in draft #292 (dash-followups 10aaca99, 58f21432), base dash-panel.
