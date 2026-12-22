# Report: js8-auto-bit (the radio reports JS8 auto replies on or off)

Branch `js8-auto-bit` from `dash-js8` (#279). No radio. 22 Dec 2026.

## What changed
- Protocol (`docs/protocol.md`, JS8_TX 0x9F): flags bits 1-7 are the automatic reply bits the radio holds (JS8_SEND action 4's value shifted left one, 0 all off); 0x01 still marks an automatic reply. JS8_TX is pushed when the bits change, besides after HELLO and on taking control as before. JS8_TX ends in its text, so it can't gain a field; the spare flag bits carry it. An older app reads only 0x01 (`web/js8.js` before this job), so it is not affected.
- Firmware (`pmr171_js8_glue.c`): `Pmr171Js8_TxMsg` sets the bits from `auto_bits`; the push-on-change check compares them too. `oproto.h` gains `OPROTO_JS8_TX_AUTO_SHIFT`.
- Page (`web/js8-ui.js`, `web/js8.js`, `web/link.js`): `J.autoBits(f)` reads the bits; the Session keeps the latest JS8_TX, so the page reads it on connect; every JS8_TX (push or answer) sets the toggle and AUTO. The toggle sends the change and shows what the answer reports.
- Older radios: the test tags v1.0-beta1-test.5 to .12 carry JS8_TX without the bits, so they report 0. The page treats a radio as reporting once a JS8_TX carries bits other than 0; when the answer to turning replies on carries none, it keeps its own toggle, as before this job. Before either, a JS8_TX with 0 leaves the toggle as it is.
- Demo (`web/demo.js`): JS8_TX carries the bits, is pushed after HELLO as the radio does, and a change of the bits is part of its push key.

## Tests
- Firmware `firmware/test/test_send_glue.c`, 9 new checks in `test_js8`: the answer to action 4 carries the bits, one push follows the change and no second, `Pmr171Js8_TxMsg` (the JS8_TX sent after HELLO) carries them, all bits on, the 0x01 flag kept beside them, off answered and pushed. On the old glue (`36193699`) 5 fail; after the fix `test_send_glue` 82 checks, 0 failed; `test_send_glue_rx` 7, 0 failed; `test_oproto` 0 failed.
- Web `web/test/js8-dash.test.js`, 3 new tests: a reconnect with auto on shows AUTO; AUTO follows another link turning replies on and off; a radio without the bits keeps the page's toggle. Against the old page the first two fail and the third passes (it guards the old behaviour); on the fix the JS8 and demo tests pass 19 of 19, and the 19 other web test files that load the demo or the link 127 of 127.
- Not run: the firmware build and the full host suite (a merge check was running; the merge-check queue runs them).

## Defaults chosen
- All seven reply bits are reported, not one "on" bit: the flags had seven spare bits, and the page shows on when any is set.

## Docs made out of date
- `docs/reports/dash-js8.md` line 38 (AUTO follows only the page's toggle) no longer holds on this branch.

## Next
- Coordinator: firmware build and merge check through the queue; review the draft pull request.
