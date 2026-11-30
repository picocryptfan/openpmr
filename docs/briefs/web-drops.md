# web-drops: the web app shows the link's drop counts and says what they mean

Agent: pmr171-dev, Opus high (web code with tests). Call budget 22, hard: about 5 for reading, 11 for code and tests, the last 6 for docs and the report. Written 30 Nov 2026 13:39 UTC by the coordinator. Web only, this repository.

## Why

Protocol 1.2's PONG carries the link's drop counts (`docs/protocol.md` row 0x05): `too_big`, `bad_crc`, `bad_len`, `idle_drops`. `web/oproto.js` decodes them, but nothing shows them, so a phone on a noisy Bluetooth link or a page with too small a max payload fails with no word why (`docs/reports/aprs-fix.md` § Next).

## Read only

`docs/protocol.md` rows 0x01 (HELLO, max payload) and 0x05, `web/oproto.js` (search `PONG_COUNTS`), `web/link.js` (the keep-alive and its PING), `web/app.js` (search `say(`), `web/test/` for the style.

## What to do

1. `web/link.js` keeps the latest counts from each PONG and how much each grew since the last one.
2. The app shows them in the link's status area (small, one line, only when any is above 0), and says once per growth, in plain words: `too_big` "The radio held back N messages too big for this page", `bad_crc` or `bad_len` "N frames arrived damaged: the cable or Bluetooth link is noisy", `idle_drops` "N part frames timed out". No repeat while a count stays the same.
3. Tests in `web/test/`: counts kept, growth found, no message at 0 or with no change, a 1.1 radio (no counts) shows nothing.
4. Report `docs/reports/web-drops.md`, at most 25 lines: items with commits, tests, Next.

## Leave alone

Firmware, the protocol, `web/oproto.js`'s encode and decode, the FT8 files (`gps-clock` may change them).

## Checks

`node --test web/test/` passes, with the new tests.

## Done when

Branch `web-drops` is pushed, worktree `~/Work/pmr171-wt/web-drops` from local `master` (`3ed274e` or later). Hand back at most 6 lines.
