# ft8-web: the FT8 and FT4 decodes in the web app

Brief: `docs/briefs/ft8-web.md`. Branch `ft8-web` from master `a6b5030`. Host only: `web/`, `tools/web-smoke.js`, docs.

## Items

1. Codec (`0d73695`): `web/oproto.js` has FT8_LIST 0x90, FT8_CTL 0x91, FT8_STATE 0x92, FT8_CLOCK 0x93 and `Cap.FT8` 8192; CTL and CLOCK in `CONTROL_TYPES`, LIST and STATE in `RADIO_TYPES`. FT8_STATE decodes a trailing u32 as `slice_cycles` when present and accepts the 6-byte form; CTL mode over 2, CLOCK at or past a day, LIST mode off or over 2 and line counts that don't match the bytes are refused with the codes firmware/oproto uses. `web/link.js` emits `ft8list` and `ft8state`. Tests in `web/test/ft8.test.js`: payload bytes printed from `oproto_msg_encode` for `t_ft8`'s values in `firmware/test/test_oproto.c` (list, empty slot, CTL, CLOCK, STATE), decoded and encoded byte for byte, plus the same refusals as `t_ft8`.
2. View (`8305d1f`): `web/ft8.js` (session calls, slot times, the decode list: slots newest first by arrival, a slot's parts joined, capped at 40 slots and 300 lines) and `web/ft8-ui.js`, the panel: mode select (FT8_CTL), "Set clock from this device" (FT8_CLOCK), the clock source and time from FT8_STATE, the longest slice when above 0, and the decodes (UTC, dB, DT, Hz, message; CQ in bold; DT hidden at phone width). Hidden unless the radio has the FT8 cap. It chains `window.pmrViews` after `settings-ui.js` rather than editing app.js. No sending.
3. Demo (`abeb137`): the demo radio has the cap, answers FT8_CTL and FT8_CLOCK with FT8_STATE (slice_cycles 0), and at each slot's end (15 s, 7.5 s in FT4) pushes 3 to 5 made-up decodes in two parts, with callsigns X1DEMO to X6FAKE (X plus a digit, issued by no country). Its clock counts from 0 until a link sets it, as the radio's own count does.
4. Docs (`cc6d1b0`): `web/README.md` has an FT8 and FT4 section and the tests line names FT8's payloads.

## Defaults chosen

- The panel does not send FT8_CTL on connect (it would change the radio's mode): mode and clock show once the user sets one, since there is no FT8 read message.
- Caps of 40 slots and 300 lines; FT4 slot times show tenths (12:00:07.5).

## Checks (on `cc6d1b0`)

- `node --test web/test/`: 37 tests, 37 pass (6 new in `ft8.test.js`).
- `tools/web-smoke.js` (headless Chromium, new FT8 steps: panel shown, FT4 on, clock set, 3 or more rows within a slot): 30 ok, all passed, twice. The first run, before the check's diagnostic was added, failed the two FT8 steps with the panel hidden and no session in the panel; not reproduced in two runs after, cause not found.
- `make -C firmware check test`: exit 0, no failing suite (the two vox glue checks skip: no `uhsdr/` in this worktree, as the brief says no fork).

## Found

- `docs/protocol.md`'s 0x90 row says "u8 n, u16 len, then n lines in len bytes", but firmware/oproto writes no length field: a 5-byte head (u16 slot, u8 mode, u8 flags, u8 n) and the lines to the payload's end. The web codec follows the C side. The row is `ft8-fixes`'s to correct.
- `web/oproto.js` still says protocol 1.1 in HELLO (`VERSION`); FT8 is 1.2. Caps gate it, so nothing breaks, but the version bump is for whoever owns the codec's version.

## A device run would confirm

1. With the radio on FT8 at 14.074 MHz, the panel's mode select sends FT8_CTL and the state line follows.
2. "Set clock" makes the clock source "set from a phone or laptop" and slots line up with real UTC.
3. Real decodes fill the list at each slot's end, parts joined; `slice_cycles` shows once ft8-fixes measures it.

## Next

Merge; correct the protocol.md 0x90 row (ft8-fixes); `ft8-tx` adds reply and CQ to this panel.
