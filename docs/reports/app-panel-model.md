# Report: app-panel-model (A-8, the A-5 panel grid; #77 round 3's brightness rows)

16 Dec 2026, branch `app-panel-model` from #77 (`0491aa99`). Code commit `4769bc4b`.

## Done
1. The front panel is a table keyed by model and board variant from HELLO_ACK (`web/settings.js` `PANELS`, `panelFor`). The PMR-171 is `6/0`: model 6 is `pmr171_rfpath_model` (`pmr171_rfpath_glue.h`), variant 0 as `pmr171_oproto_glue.c:1587` opens the link. The TBR-119 and Q900 get their own rows later.
2. Keys: every key KEY carries (`oproto.h` enum `oproto_key`, mapped in `pmr171_oproto_glue.c` `key_code`): digits 0-9, MODE, BAND, MENU, RF, BW, AF, PA, UP, DOWN, LEFT, RIGHT and the knob press (KNOB, shown as "Knob press"); the knob's turn stays as its two buttons. Groups of three-key rows (keypad, function keys, arrows and knob) fit at 390 px; the KNOWN line in `tools/layout-check.js` is gone.
3. A model and variant with no table shows no keys and no turn buttons, with a line naming the model and board.
4. Brightness and LED brightness: `tools/settings-table.js` writes a rev column (settings.h `ST_F_REV`) into `web/settings-table.js`. `shownValue` and `controlOf` use it: the field shows the top minus the stored value, its range is 0 to hi - lo, and a typed value stores hi - typed. The +/- buttons send SET_STEP, which the radio steps up as shown (`settings.c:760`); the demo radio now does the same and shows its text reversed.
5. The demo radio reports model 6 (it stands in for the PMR-171), so the demo shows the panel.

## Brief against the code
- `app-gaps.md` job 2 says KEY carries every key already. It does not: SPLIT, R/X, DSP, A/B, `.` and the four keys with no name (codes 11, 14, 16, 30, `keys_map.c`) have no KEY id, so the app can't press them. Left out; adding them needs new KEY ids in the firmware.

## TX keys
KEY has no PTT or TUNE id (`oproto.h:216-221`); `key_code` maps none, and `Panel.send` refuses a name not in `O.KEYS` (tested with PTT). TUNE is the mic's `*` (code 14, likely) and has no KEY id. That alone does not keep TX off the panel (Aram's review of 670618ab): a long press on 1 to 4 starts that A-CALL slot (`UK_A_AUTOCALL`, `firmware/uikeys/uikeys.c`), which sends after A-CALL's own TX check, and PA's long press switches the TX lock. Since round 3 the app sends those five as a short press only (below). Whether a short press of any key can key TX on some screen was not checked.

## Not known
- Where each key sits on the radio: not in `docs/hardware-reference.md` or `firmware/keys/keys_map.c` (matrix pairs only), so the keys are grouped by what they do, not laid out as on the radio. A photo of the front panel or the manual's panel drawing would settle it.
- The key names are "likely" in `keys_map.c` (digits a guess by matrix position); the link sends codes the firmware acts on by name, so what each button does follows the firmware, whichever physical key it is.
- Before the radio knows its model, `pmr171_rfpath_model` is 0xFF; the app then shows no panel. Whether a HELLO can arrive before it is set: not checked.

## Radio row (receive only)
1. Connect the app over USB; the panel shows 3 groups and 22 keys. Read HELLO_ACK's model and variant (6, 0 expected).
2. Press MODE, BAND, MENU, the knob press and one digit from the app; each acts as the radio's own key does. Note any that differs.
3. Settings › Display › Brightness: type 5, the screen goes brightest and the radio's page shows 5; press - once, it shows 4.

## Tests (on `4769bc4b`)
- `node --test web/test/`: 315 of 315 pass; new `web/test/panel.test.js` (4 tests: the PMR-171 table, unknown models, each key's KEY code with press, hold and release, the two brightness rows both ways).
- `tools/page-load.js`: pass, 2 cases. `tools/layout-check.js`: pass in 152 cases of 19 views, 0 known failures. `tools/settings-table.js --check`: up to date.

## Defaults chosen
- Exact match on model and variant, no fallback to another variant: a variant with no row shows no panel.
- No dependencies added; no permission changes. Docs made out of date: `app-gaps.md` A-8 and A-5 (the panel grid), `docs/app-nav-design.md` §6's review job 5 for the panel grid.

## Round 2 (17 Dec 2026): the panel as on the radio
- Merge of `origin/master` (79 commits, no conflicts, no rerere resolution): `d2ef2f66`. It made `web/settings-table.js` out of date (settings.c changed on master); written again in `34fb2b45` (5 rows added).
- `34fb2b45`: `PANELS['6/0']` now holds the radio's layout (the front-panel photo's text, `docs/hardware-reference.md` Front panel): two blocks of 3 x 5 and the knob beside R/X, 30 keys and the knob press. Keys with no KEY id (power, SPLIT, R/X, `.`, PTT, TUNE, A/B, NR, DSP) are drawn dashed, never enabled by control, send nothing, and their hover text and click say the app has no link id for them; PTT and TUNE say they key up and the app has no key for them. `Panel.send` still refuses any name not in `O.KEYS`.
- Aram's first point (two fingers: the first key's release never sent): fixed in `34fb2b45`. The hold timer and held key were one shared pair, so a second key's hold overwrote the first; each button now keeps its own timer and hold. The firmware holds one link key at a time (`pmr171_oproto_glue.c:774`, `lk_code`), so the second hold lets the first key go there anyway; the app's release of the first is then answered at once. No automated test: the web tests have no DOM; the radio row below covers it.
- Aram's second point (a slow tap counts as a long press): not changed, the fix is not clear. The app sends HOLD 500 ms into a touch, and the radio's long press is 1500 ms of hold (`keys.c:4`, `long_ms`), so by the code a 0.6 s tap holds the key about 0.1 s on the radio, a short press. A radio row settles it (row 4).
- Aram's third point (390 px not checked): `tools/layout-check.js` below.
- `3fd72cd7`: `docs/hardware-reference.md` Front panel, in our own words from the layout text only.

Radio rows (receive only), added:
4. Hold MENU in the app for 0.6 s, then for 2.5 s; note which one does MENU's long-press action.
5. Hold BAND with one finger, then hold MODE with another, let go of both; the app says "Let go of" for each, and the radio holds no key after.

Tests on `34fb2b45`: `node --test web/test/` 316 of 316 pass (`panel.test.js`: the layout row by row, and a new test that the 9 unlinked keys send nothing); `tools/page-load.js` pass, 2 cases; `tools/layout-check.js` pass in 152 cases of 19 views, 0 known failures (the 390 px panel looked at in its screenshot: three keys a row, both blocks and the knob fit).

Next: the coordinator's review of the draft pull request; then the radio row above.

## Round 3 (17 Dec 2026): Aram's review of 670618ab
- `9e3066e0`, point 1: `Panel.hold` marks the key held when HOLD is asked for, not on its answer, and waits up to 6 s for that answer (`HOLD_MS`: the radio answers at its 1.5 s long press or on release, and lets go itself after 5 s). `Session.request` takes a reply time and a tag per request. `release` drops a HOLD not yet sent; while a sent HOLD is unanswered, RELEASE goes at once, past the queue (the radio then answers the HOLD at once, `docs/protocol.md` KEY_DONE); else in turn. Blur and a closed link release every held key, in-flight holds included.
- `9e3066e0`, point 2, the owner's decision (17 Dec 2026, "Yes to all"): 1 to 4 and PA short press only, `pressOnly` in `PANELS['6/0']` with each key's reason; `keyHolds` and `holdNote`. Their buttons start no hold timer and say why on hover.
- Tests (`web/test/panel.test.js`), each failing on 670618ab: a HOLD answered at 1.2 s; focus lost 300 ms and 1200 ms into a hold (RELEASE within 100 ms, no long press at 1.5 s), against a fake radio that answers as protocol.md says; a hold let go before its HOLD goes out sends nothing; 1 to 4 and PA refuse a hold and press. The key-code test now expects no HOLD for those five.
- The TX wording: corrected above and in the pull request's description, its safety box ticked.
- Not done: point 3 (#77's fa0f225b): the coordinator brings the branch up to date. The follow-ups (main button only, pointer capture, `visibilitychange` and control lost, `wasHeld` after a slide off): not changed; the panel's pointer handling has no test harness here, and the brief asks for a failing test with each fix.
- Not known: whether the radio takes a RELEASE sent before the HOLD's answer as the protocol says; radio row 6 settles it.

Radio row (receive only), added:
6. Hold MENU in the app, switch to another window after 1 s; the radio does not do MENU's long press, and holds no key after.

Tests on `9e3066e0`: `node --test web/test/` 321 of 321 pass.
