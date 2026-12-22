# dash-frame: the app dashboard's frame (job 1)

Branch `dash-frame` from master `1c40d33c`, brief `dash-frame` (22 Dec 2026), design `docs/app-dashboard.md` § 1 and § 8 (draft #253). No radio, no firmware build. Code commits `96389710`, `b04db9a1`.

## Done
- `65d23eca`: the design doc and mock-ups from `origin/app-dashboard` (`docs/app-dashboard.md`, `docs/design/app-dashboard/*.html`), unchanged.
- `96389710`, `b04db9a1` (`web/index.html`, `web/nav.js`): wider than 40rem a bar runs across the top: OpenPMR, the dashboards Radio, FT8, JS8, Text, CW, Pictures (each opens today's view: operate/receive, digital/ft8, digital/js8, digital/keyboard, operate/cw, digital/pictures), Menu, the link line (a copy of `#status`, aria-hidden), the UTC clock, and Hold to transmit with its reason at the right end. `#ptt` and `#ptt-why` moved there from the strip, ids and PTT code unchanged.
- Landscape: the bar, the strip, then today's side list, view and scope columns. Portrait: the bar, the strip, the scope across the width, then the side list and the view. Under 64rem in landscape, today's two-column layout under the bar.
- Under 40rem the bar is `display: contents`: only Hold to transmit shows, in a grid row under the strip, where the phone had it. The phone's other rules are unchanged; its grid gained the `ptt` row.
- With touch (`pointer: coarse`, wider than 40rem): buttons, fields, selects, summaries, file buttons, checkbox rows and the side list's links are at least 44 px.
- `tools/layout-check.js`: the design's sizes added (1920x1080 mouse; 1280x800 and 820x1180 with touch emulated, at 16 px), a vertical page-scroll check, the bar in the panel check, a 44 px target check under touch (once per view, light), `--size WxH,...` for quick re-checks. The strip may be 130 px tall under 1024 px wide (two rows in portrait), 90 above.
- Tests changed for the design: `web/test/strip.test.js` now asserts PTT is in the bar at its right end and not in the strip (it asserted the old place), the phone grid's `ptt` row, and the landscape and portrait frames; `web/test/nav.test.js` gained a test of the bar's dashboards.

## Defaults I chose
- Menu shows or hides the side list (`body[data-side]`), shown at load, not remembered, until `dash-menu` brings the menu. The side list stays in landscape for now, since it holds Connect, Try the demo and Theme.
- The name and the link line hide between 40rem and 60rem, as in the mock-up.
- The new sizes run at 16 px text only; 1366x768 and 390x844 keep 16 and 24 px.

## Tests (on `b04db9a1`, run under nice with a merge check running elsewhere, load about 30 to 45)
- `web/test` (all 47 files, light): 341 of 341 pass.
- `tools/layout-check.js`, full run on 351c5308: 280 cases in 20 views, only the 4 known failures (the front panel keys on a phone). The three Channels file buttons (Import CSV, Import repeater list, Restore) were held at 42 px under touch by `#channels .button-like { min-height: 40px }` (`web/index.html:161`, an id outranks the touch rule's classes); `#channels .button-like` is now in the `(pointer: coarse)` rule only, so a mouse sees no change.
- `tools/web-smoke.js`, run twice: 1 failure both times, "the radio's menu reads into the Settings view": the check expects 48 rows, the demo gives 68 ("Read 68 settings in 7 groups"). This job changed no settings or demo code; whether master fails the same way is not known (not run on master).

## What I saw (shot at 1366x768, light, Receive, demo)
- One bar: OpenPMR, the tabs with Radio marked, Menu, "Connected to the demo radio, protocol 1.6.", the UTC time, "You have control." and a red-outlined Hold to transmit at the right edge. Under it the strip in one row (dial, -/+, Step, Mode, Sideband, Filter, Power, meters), then the side list, the DSP view and the scope.

## For job 2 (`dash-screen`)
- The strip's dial, meters and -/+ are where the screen goes: the `strip` grid area sits between `dash` and the columns in every frame.
- Hold to transmit is in `#dash .ptt-row`; `strip.js` still marks `#strip.tx` from its `aria-pressed`, wherever it is.
- The touch rules are in one `(min-width: 40.0625rem) and (pointer: coarse)` block at the end of the style sheet.

## Next
- Job 2, `dash-screen` (branch `dash-screen`, from this one): the virtual screen in the strip's grid area.
- Update `tools/web-smoke.js`'s 48 to the demo's settings count once master is checked (owner of that check: whoever changed the demo's settings).
