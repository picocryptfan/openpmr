# send-web: FT8 and FT4 sending and the decoders in the web app

Brief: `docs/briefs/send-web.md`. Branch `send-web` from `c87c4c6`. Host only: `web/` and docs.

## Items

1. **Codec** (`5176a6a`): 0x94 DECODE and 0x97 FT8_TX in `RADIO_TYPES`, 0x95 FT8_STATION and 0x96 FT8_SEND in `CONTROL_TYPES` (FT8_STATION goes both ways, so not in `RADIO_TYPES`), `Cap.FT8_TX` 16384, `Err.NOT_STORED` 10 and `Err.RX_ONLY` 14 with its text, a `rest` tail's maximum checked on decode (BAD_VALUE, as the C side), FT8_SEND's action and parity checks, `decodeCheck` as `oproto_decode_check`. Failing before: "every good vector both ways" and "every bad channel payload is refused" (`OprotoError: type 149`); both pass, `vectors.json` unchanged. Tests: `web/test/send.test.js` (types, each type both ways, 21 refusal rows plus DSC info and encode limits).
2. **Models** (`5176a6a`): `web/ft8.js` gains `setStation`, `send`, `stop`, `txLine`, `caller`, `checkCall`, `checkGrid`; new `web/decoders.js` (DECODER item 540, `parse`, `dscFields`, `Records`); `link.js` emits `ft8tx`, `ft8station`, `decode`.
3. **Demo** (`5176a6a`, item 4 of the brief): FT8_STATION stored and read back; FT8_SEND walks a made-up QSO a step a slot (X7DEMO, the station's own call), FT8_TX pushed on change and each watchdog minute, stop and watchdog stops; `rxOnly` option gives ERROR 14; DECODER in its menu (item 540) pushes a made-up NavTex message, DSC call or Hell columns every 20 s.

4. **Send panel** (`6e74c9b`, `ft8-ui.js`, `index.html`): shown with cap bit 14; station saved with FT8_STATION and shown as read back; parity and offset; Call CQ, Answer on CQ and call rows (the button column shows only with control), Send once; FT8_TX line (`F.txLine`); a full-width Stop sending button, sticky at the panel's foot, red while a run is on, enabled whenever the cap is there (a refusal says why). Refusals show `link.js`'s text, 14 as "receive-only image". Tested through the model and demo (`send.test.js`); the page by `tools/web-smoke.js` (no console errors), not the panel's taps.
5. **Decoder view** (`6e74c9b`, `decoders-ui.js`): shown when SET_GET 540 answers; DECODER select (control needed); NavTex header, state and text, DSC fields as a list, DSC text lines, Hell as a canvas strip. Phone width by CSS grid and wrapping; not looked at on a phone.
6. **README** (`6e74c9b`): the send panel and the decoder view.

## Defaults and findings

- HELLO version: the brief says the C side moved on, but `firmware/oproto/oproto.h` still has `OPROTO_MINOR 1u` (its comments say 1.2 and 1.3). Followed the code: the web HELLO stays 1.1. If the protocol is meant to be 1.3, the C define and `docs/protocol.md` need it first.
- `settings.test.js` counted the demo's 32 menu items; the demo now has 33 (DECODER), so the count moved to 33. `tools/web-smoke.js` likewise 27 to 28 settable rows.
- No FT8_STATION read without a write (an empty one clears): the panel shows the station only once saved, or when the radio pushes it. Reading config ids 525-532 through settings would fill it at connect.
- Send once's step: the demo reports step 0 while sending one message; the C side's step for it was not checked (`send-review` reads the send path).
- DECODER goes through SET_GET and SET_VALUE with item id 540, as the brief says; that assumes the fork's menu walk gives the config id as the item id. A device run confirms it.

## Checks (on `6e74c9b`)

- `node --test web/test/`: 44 pass, 0 fail (37 before, 2 of them failing on master).
- `node tools/web-smoke.js`: all passed.
- `make -C firmware check test`: passed, no make errors; the 8 fork glue checks skipped (no `uhsdr/` in this worktree, as the brief says).

## A device run would confirm

1. HELLO_ACK has cap bit 14; FT8_STATION saves and reads back; a bad callsign gets ERROR 3 shown.
2. Dummy load, owner present: Call CQ keys in the chosen slot at the offset; the line walks the steps; Stop unkeys at once.
3. A receive-only image: Call CQ shows "receive-only image".
4. DECODER through SET_VALUE 540 changes the radio's menu; NavTex on 518 kHz and DSC records list as laid out.

## Next

Coordinator: review and merge. Later: read the station at connect (config ids 525-532), the panel's taps in the smoke run.
