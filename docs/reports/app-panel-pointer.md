# Report: app-panel-pointer (17 Dec 2026)

The follow-ups from Aram's review of #81, on branch `app-panel-pointer`, stacked on `app-panel-model` (f66e2923).

## Done

1. The panel buttons' press and hold moved from `web/settings-ui.js` into `web/settings.js` as `PanelButtons`, with the behaviour unchanged, so it can be tested without a browser. A new test file, `web/test/panel-buttons.test.js`, fakes the button, window, page, session and clock, the way the other web tests fake their parts. No new dependency. Commit 2d5c8756.
2. A hold starts only on the main button (`e.button === 0`) and captures the pointer (`setPointerCapture`). It lets go on `lostpointercapture`, when the page is hidden (`visibilitychange`) and when control is lost (an `access` event other than CONTROL), as well as on the window's blur as before. Commit dcd8c962.
3. A keyboard press of a key (a click with `detail` 0, from Enter or Space) is always a press. After a finger slid off a held button no click came, so `wasHeld` stayed true and the next keyboard press was ignored. Commit 05481945.
4. `Panel.hold()` refusing keys 1 to 4 and PA: this was already in f66e2923 (`hold()` checks `keyHolds(this.session.radio, name)`), and `panel.test.js` already tests it ("keys 1 to 4 and PA take a short press only"). Aram's line describes what #81 does, so no change was made and no new test was added.

## Tests that failed before each fix

Run on 2d5c8756, which is f66e2923's behaviour moved unchanged: 2 passed, 5 failed.
- Main button, capture, hidden page and lost control (Done 2, fixed in dcd8c962): "only the main button starts a hold, and it captures the pointer"; "a hold is let go when the button loses the pointer's capture"; "the page hidden lets every key go; shown again, nothing"; "control lost lets every key go; control kept, nothing".
- Keyboard press after sliding off (Done 3, fixed in 05481945): "after a finger slides off a held button, the next keyboard press of it is a press". It still failed on dcd8c962.

On f66e2923 itself, the whole new test file fails because `PanelButtons` doesn't exist there.

## Test counts on 05481945

`node --test web/test/`: 328 tests, 327 passed, 1 failed. The failure was "a key set, a list, Crypt on and off, a clear: the Keys page works on the demo" (`demo-caps.test.js`). I ran that file twice more on its own and it passed 4 of 4 both times, and it passed 4 of 4 on 2d5c8756 too. The cause of the one failure is not known. `node --check web/settings-ui.js` passes. No firmware was built, no host suite was run, and no radio was used.

## Choices made

- I kept `pointerleave` as a release, so a hold still lets go when sliding off in a browser where pointer capture fails. When capture works, the browser sends `pointerleave` only after the pointer is up.
- When the page is hidden, or focus or control is lost, every button's timer and hold is cleared and `Panel.releaseAll()` runs once. Each button does not send its own RELEASE. `wasHeld` is kept, so a pointer click that ends a hold that was cut short is still not a press.
- I did not check whether the firmware lets go of a held key when control moves to another client. The radio lets go by itself after 5 s with no release (docs/protocol.md, Keys).

## Not tried in a browser

The fakes cover the event order these tests use. No real browser or phone was used, so what a browser sends after a captured pointer slides off (whether a click comes) was not checked.

## Fix after Aram's review of 98591f16 (17 Dec 2026)

- 8c731c7d: the pointer capture is taken in the hold timer, just before `hold`, not on `pointerdown`. In Aram's Chromium run with a mouse, capture from the first moment stopped `pointerleave`, so a press slid off and let go elsewhere pressed or held the key. A capture refused at that point holds nothing (Aram's second follow-up), since no release on this button would be certain.
- Tests: a new fake (`slideOffAndUp`) sends what Aram's table shows a browser sends: `pointerleave` without capture; `pointerup`, `lostpointercapture` and `click` on the button with it. On 98591f16's `settings.js`, 3 of 9 tests in `panel-buttons.test.js` fail: the slide-off case (it got a press), the capture-refused case, and "only the main button starts a hold", whose assertion now checks the capture comes at the hold, not at the press.
- `node --test web/test/` on 8c731c7d: 330 tests, 330 passed.
- Still not checked in a real browser by us; Aram's table is the evidence. Follow-ups not done here (left for the next review): `letGoAll()` in `closed()` and before a redraw; the report line on the second RELEASE removed after focus loss.

## Follow-ups from Aram's review of 98591f16 (fix-99-2, 17 Dec 2026)

- cb650924, `letGoAll()` in `closed()` and before a redraw: `web/settings-ui.js:230` `closed()` now calls `buttons.letGoAll()` (was `panel.releaseAll()` only, which left button timers running and `held` set); `connected()` calls it first, line 225, before the old `Panel` is replaced and `drawPanel()` binds the keys again. `bind()` (`web/settings.js:341`) also stops the timer of the button it replaces. New tests in `panel-buttons.test.js`: "a key bound again ... never holds from the old button's timer" and "the page lets every key go when the link closes and before the panel is drawn again" (reads `settings-ui.js`, as `activations.test.js` reads `spots-ui.js`) both fail on 8819654e; "letGoAll stops a hold not yet started and lets go of a held key, once" passes there too (a guard, not a fix).
- `setPointerCapture` throwing: already fixed in 8c731c7d (`web/settings.js:358`, a refused capture returns before `hold`).
- The second RELEASE: at f66e2923 the window's blur (`settings-ui.js:229`) stopped the timers and called `panel.releaseAll()` but left each button's `isHeld` set, so the pointer's later `pointerup` or `pointerleave` (line 200) sent a second RELEASE. `letGoAll()` clears `held`, so it no longer does; the test "the page hidden lets every key go" checks it. This came with 2d5c8756, so that commit was not unchanged behaviour in this one point.
- How a held key lets go: panel or window left (blur, page hidden) and control lost: `watch()` and `follow()`, `settings.js:374-378`. Redraw: `connected()` line 225. Link closed: `app.js:200` calls `pmrViews.closed()`, which calls `letGoAll()`; with the link gone its RELEASE can't be sent (the error is dropped in `releaseAll()`), so the radio's own end of a hold decides. `settings.js:285` says the radio lets go after 5 s with no release; not checked against the firmware in this job.
- `node --test web/test/` on cb650924: 333 tests, 333 passed. Not run in a browser.

## Next

The coordinator retargets this PR to `master` once #81 merges, and runs the merge check.
