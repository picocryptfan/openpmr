# send-web: FT8 and FT4 sending and the decoders in the web app

Brief: `docs/briefs/send-web.md`. Branch `send-web` from `c87c4c6`. Host only: `web/` and docs.

## Items

1. **Codec** (commit below): 0x94 DECODE and 0x97 FT8_TX in `RADIO_TYPES`, 0x95 FT8_STATION and 0x96 FT8_SEND in `CONTROL_TYPES` (FT8_STATION goes both ways, so not in `RADIO_TYPES`), `Cap.FT8_TX` 16384, `Err.NOT_STORED` 10 and `Err.RX_ONLY` 14 with its text, a `rest` tail's maximum checked on decode (BAD_VALUE, as the C side), FT8_SEND's action and parity checks, `decodeCheck` as `oproto_decode_check`. Failing before: "every good vector both ways" and "every bad channel payload is refused" (`OprotoError: type 149`); both pass, `vectors.json` unchanged. Tests: `web/test/send.test.js` (types, each type both ways, 21 refusal rows plus DSC info and encode limits).
2. Models: `web/ft8.js` gains `setStation`, `send`, `stop`, `txLine`, `caller`, `checkCall`, `checkGrid`; new `web/decoders.js` (DECODER item 540, `parse`, `dscFields`, `Records`); `link.js` emits `ft8tx`, `ft8station`, `decode`.
3. Demo: FT8_STATION stored and read back; FT8_SEND walks a made-up QSO a step a slot (X7DEMO, the station's own call), FT8_TX pushed on change and each watchdog minute, stop and watchdog stops; `rxOnly` option gives ERROR 14; DECODER in its menu (item 540) pushes a made-up NavTex message, DSC call or Hell columns every 20 s.

## Defaults and findings

- HELLO version: the brief says the C side moved on, but `firmware/oproto/oproto.h` still has `OPROTO_MINOR 1u` (its comments say 1.2 and 1.3). Followed the code: the web HELLO stays 1.1. If the protocol is meant to be 1.3, the C define and `docs/protocol.md` need it first.
- `settings.test.js` counted the demo's 32 menu items; the demo now has 33 (DECODER), so the count moved to 33.
- DECODER goes through SET_GET and SET_VALUE with item id 540, as the brief says; that assumes the fork's menu walk gives the config id as the item id. A device run confirms it.

## Next

Send panel in `ft8-ui.js`, decoder view, README lines.
