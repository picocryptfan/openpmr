# send-web: FT8 and FT4 sending and the decoders in the web app

Agent: pmr171-dev, Opus high (app code that asks the radio to transmit). Call budget 45, hard: about 6 for reading, 26 for code and tests, the last 13 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 11:31 UTC by the coordinator. Host only: `web/` and docs, no fork, no builds.

## Why

`ft8-tx` (`docs/reports/ft8-tx.md`) lets the radio call CQ, answer a decode and send one message (types 0x95 FT8_STATION, 0x96 FT8_SEND, 0x97 FT8_TX, cap bit 14), and `decoders-glue` (`docs/reports/decoders-glue.md`) sends NavTex, DSC and Feld Hell text as 0x94 DECODE. The web codec knows none of them, so two web tests fail on master (every good vector both ways; every bad payload refused), and a phone or laptop can't use either. The owner wants the radio fully usable from a phone or laptop with no other software.

## Read only

- `docs/reports/ft8-tx.md` § Items, § Link and § Next; `docs/reports/decoders-glue.md` § Items and § Defaults; `docs/protocol.md`, the 0x94-0x97 rows.
- `firmware/oproto/oproto.[ch]` for the exact byte layouts (the C side is the reference) and `firmware/oproto/vectors.json`.
- `web/oproto.js` (the codec, `Cap`, `CONTROL_TYPES`, `RADIO_TYPES`, the HELLO version), `web/ft8.js` or wherever ft8-web put the FT8 panel, `web/demo.js`, `web/link.js` (refusal codes), one view and its test for the style. Open by function.

## What to change

Worktree `~/Work/pmr171-wt/send-web`, branch `send-web` here from local `master` (`31afca7` or later); the coordinator makes it and sets the commit identity. The merge check of that master may still be running when you start: work on.

1. **Codec:** 0x94 DECODE, 0x95 FT8_STATION, 0x96 FT8_SEND, 0x97 FT8_TX and `Cap.FT8_TX` 16384 in `web/oproto.js`, each in `CONTROL_TYPES` or `RADIO_TYPES` as `docs/protocol.md` says. HELLO sends the protocol version the C side now has (it still says 1.1). Both failing web tests pass with no change to `vectors.json`; add tests in `web/test` for each new type both ways and each refusal.
2. **Send panel** in the FT8 view, shown only with cap bit 14: the station (callsign and grid, sent as FT8_STATION and read back), the parity and audio offset, Call CQ, Answer on a decode row, Send one message (standard and nonstandard messages only: ft8_lib can't pack free text), and a Stop button that is always reachable and large. FT8_TX drives a line showing the run, the step and why the last one stopped, and the watchdog's time left. Refusals show the reason from `link.js` (14: receive-only image). The panel never sends on its own: each send is one tap by the operator.
3. **Decoder view:** the DECODER choice (off, NavTex, DSC HF, DSC VHF, Hell) through the existing settings path (config id 540), and a list of DECODE records: NavTex messages with their header and error count, DSC calls laid out by field (format, category, from, to, position, time), Hell text as a line. Phone width.
4. **Demo:** `demo.js` answers FT8_STATION and FT8_SEND with FT8_TX steps that walk a made-up QSO with callsigns that are clearly not real, and pushes a made-up NavTex message and a DSC call now and then.
5. **Docs:** `web/README.md`, a line or two each for the send panel and the decoder view.
6. **Report** `docs/reports/send-web.md`, at most 40 lines: each item with its tests and commits, what a device run would confirm, Next.

## Leave alone

- No device calls, no serial port. No change to `firmware/`, `pmr171/`, `docs/protocol.md` or `vectors.json`: if one is wrong, say so in the report.
- `send-review` reads the radio's send path meanwhile; nothing for you to wait on.

## Checks

- The web tests (`web/test`, the runner they already use), all passing; `node tools/web-smoke.js` if it runs here (screenshots go to `build/web-smoke`); `make -C firmware check test`, under a timeout of 900 s or more (another job's build may hold the machine).
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin send-web` the first time).
- Running record: write `docs/reports/send-web.md` at your first commit and keep it current, committed and pushed inside a command you run anyway.
- Past about 150k tokens of context with work left: commit, push, list what's left in the report and stop.

## Done when

Branch `send-web` is pushed with the checks passing. Hand back at most 8 lines.
