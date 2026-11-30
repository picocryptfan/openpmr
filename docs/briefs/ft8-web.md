# ft8-web: the FT8 and FT4 decodes in the web app, live and in the demo

Agent: pmr171-dev, Opus high (app code a phone or laptop uses to run the radio). Call budget 40, hard: about 6 for reading, 22 for code and tests, the last 12 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 10:37 UTC by the coordinator. Host only: `web/` and docs, no fork, no builds.

## Why

`ft8-rx` (`docs/reports/ft8-rx.md`) decodes FT8 and FT4 on the radio and sends the decodes on the link (types 0x90-0x93, cap bit 13), but the web app can't show them yet (its item 7). The owner wants the radio fully usable from a phone or laptop with no other software.

## Read only

- `docs/reports/ft8-rx.md` § Items 6-7 and § Next; `docs/protocol.md`, the 0x90-0x93 rows and how CHAN's list is framed.
- `web/oproto.js` (the codec, `Cap`, `CONTROL_TYPES`, `RADIO_TYPES`), `web/demo.js`, `web/app.js`, `web/index.html`, one existing view and its test (`web/memories.js`, `web/test/memories.test.js`) for the style. Open by function.
- `firmware/oproto/` for the exact byte layout of 0x90-0x93 (the C side is the reference).

## What to change

Worktree `~/Work/pmr171-wt/ft8-web`, branch `ft8-web` here from local `master` (`1ea00f2` or later); the coordinator makes it and sets the commit identity. The merge check of that master may still be running when you start: work on.

1. **Codec:** types 0x90 FT8_LIST, 0x91 FT8_CTL, 0x92 FT8_STATE, 0x93 FT8_CLOCK and `Cap.FT8` 8192 in `web/oproto.js`; CTL and CLOCK in `CONTROL_TYPES`, LIST and STATE in `RADIO_TYPES`. FT8_STATE ends with a u32, the longest decode slice in CPU cycles (0 until measured), which `ft8-fixes` adds on the radio side meanwhile: decode it when present and accept a message without it. Tests in `web/test/ft8.test.js`, using the byte vectors `firmware/oproto`'s tests use, so both sides agree.
2. **View:** an FT8 panel: mode (off, FT8, FT4) sent as FT8_CTL, the clock source from FT8_STATE, a "set clock from this device" button sending FT8_CLOCK, and a scrolling list of decodes per slot (time, SNR, offset, message), newest at the top, capped in length. Works at phone width. Hidden when the radio lacks the cap.
3. **Demo:** `demo.js` answers FT8_CTL and FT8_CLOCK with FT8_STATE and, while on, pushes a few made-up decodes every 15 s (7.5 s in FT4), with made-up callsigns that are clearly not real ones.
4. **Docs:** `web/README.md` gets the FT8 panel in a line or two.
5. **Report** `docs/reports/ft8-web.md`, at most 40 lines: each item with its tests and commits, what a device run would confirm, Next.

## Leave alone

- No sending: no reply or CQ buttons (that is `ft8-tx`). No device calls, no serial port.
- `ft8-fixes` runs meanwhile in the fork, `firmware/ft8`, `firmware/oproto` and `pmr171/`: keep out of them. `docs/protocol.md` is theirs; if you find it wrong, say so in the report.

## Checks

- The web tests (`web/test`, the runner they already use) and `make -C firmware check test`, each under a timeout of 900 s or more (another job's build may hold the machine).
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin ft8-web` the first time).
- Running record: write `docs/reports/ft8-web.md` at your first commit and keep it current, committed and pushed inside a command you run anyway.
- Past about 150k tokens of context with work left: commit, push, list what's left in the report and stop.

## Done when

Branch `ft8-web` is pushed with the checks passing. Hand back at most 8 lines.
