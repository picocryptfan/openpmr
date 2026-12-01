# js8-web: JS8 in the web app (receive): the codec, the panel, the demo

Agent: pmr171-dev, Opus high (code). Call budget 30, hard: about 5 for reading, 17 for code and tests, 3 for the checks, the last 5 for the report. Items in priority order. Written 1 Dec 2026 23:40 UTC by the coordinator. Main repository only (`web/`, `tools/web-smoke.js`, docs), no fork, no device calls, no ARM builds.

## Why

`js8-link` (report `docs/reports/js8-link.md` on its branch) added JS8_LIST 0x9A, JS8_MSG 0x9B, JS8_TABLE 0x9C, JS8_CTL 0x9D and cap bit 17 to the radio and the C and Python codecs. The shared vectors now hold them, so two `node --test web/test/` tests fail until `web/oproto.js` knows them. The owner's aim: the radio controlled 100% from a phone or laptop.

## Start

Your branch starts from `js8-link`.

## Read only

`js8-link.md`, `docs/reports/js8-host.md` ("What the protocol needs for the web app's chat"), `docs/reports/ft8-web.md` (the model to follow). `docs/protocol.md` (rows 0x9A-0x9D). `web/oproto.js`, `web/ft8.js`, `web/ft8-ui.js`, `web/demo.js` by function.

## What to do

1. **Codec:** 0x9A-0x9D and `Cap.JS8` in `web/oproto.js`, in the right type lists, every vector passing; bad inputs refused as the C codec refuses them.
2. **Panel:** `web/js8.js` and `web/js8-ui.js` as FT8's: the decode list, the joined messages, the activity list and the messages to our callsign; the submode and clock offset (JS8_CTL). Receive only: no send control yet (sending is a later job).
3. **Demo:** the demo radio has the cap and pushes a few made-up JS8 decodes and a message per slot, with callsigns no country issues (as FT8's demo, X plus a digit).
4. **Docs:** `web/README.md` gets a JS8 section.

## Leave alone

The fork, `firmware/`, `pmr171/` (the codec there is done), other panels beyond a menu entry. No secrets, no real callsigns or locations in the demo. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: `timeout 300 node --test web/test/` all pass; `node tools/web-smoke.js` if FT8's job used it.

## Report

`docs/reports/js8-web.md`, at most 25 lines: each item with commits, tests, Next. Branch `js8-web` pushed. Hand back at most 5 lines.
