# chan-trace: every field of the stock's channel record, and what the stock's channel mode does

Agent: pmr171-dev, Opus high. Call budget 30, hard, docs only: about 14 for item 1, 8 for item 2, 3 for item 3, the last 5 for the docs and the report. Items are in priority order. Written 29 Nov 2026 22:54 UTC by the coordinator. Owner's request (29 Nov 2026): "make sure we have a channel programming built in". Roadmap 17, 47, 49.

## Why

Channel programming on the radio, over USB and in the web app (jobs `channels-proto`, `channels-store`, `channels-ui`) needs every field of the stock's 116-byte record named. `firmware/channel/channel_manager.h` names only the name, frequencies, modes, flags, CTCSS indexes and band; `scan-memories` had to guess the tone order and the CW modes. Without the rest, the editor can only keep unknown bytes as stored.

## Read only

`firmware/channel/channel_manager.h`, `firmware/calib/calib.h` (the sector-14 block), `firmware/memmap/` (its two guesses), `docs/reports/scan-memories.md` § MEM mapping and § MEM gaps, `docs/stock-firmware.md` (search "channel", "0x40", "0x41", "0x44"), `docs/reports/start-trace.md` § 5, the stock analysis in `$STOCK_ANA_DIR` as the earlier trace jobs used it.

## What to change

Worktree `~/Work/pmr171-wt/chan-trace`, branch `chan-trace` (the coordinator makes it and sets the commit identity). Docs and header comments only.

1. The record: each field of the 116 bytes named from the stock image, by what writes and reads it (the channel screens, a recall, the CAT 0x40 and 0x41 wire records, the Ethernet channel commands): power, bandwidth, RX and TX CTCSS (the index order, checked against the stock's tone table), DCS each way with its polarity, step, offset and shift, TX off or busy lock, a scan or skip bit if the stock has one, the split flag, and the DMR fields (channel type, call id or talkgroup, own id, RX and TX colour codes, slot, call format, RX group, encryption on and the key index; say where keys live, never their values). Also records 1000 and 1001 (the work copy) and the stored current channel number. A table in `docs/stock-firmware.md` § Channel record: offset, size, meaning, values, confidence. Fields you can't name stay "unknown".
2. The channel mode: what the stock does on the radio (switch VFO and channel, pick a channel, store the VFO into a channel, rename, delete, what a recall sets: mode, filter, tones, power, split), whether an edit reaches flash at once or at the next save, which fields the PC software can set through 0x40 and 0x41 (their 24 and 32 bytes against the record), and the bytes of 0x44 that start-trace left unnamed if it's cheap. A few lines in `docs/stock-firmware.md` beside the channels line.
3. `firmware/channel/channel_manager.h`: comments name the fields found, with no layout, size or codec change; the report answers `scan-memories`' two guesses (the tone order, CWL and CWR).

## Leave alone

All code but those comments; no builds, no device, no `openocd`. Our own words: no disassembly listings or byte dumps in any file. The sector-14 block in the stock flash backup holds this unit's own channels and settings: read no values from it into any file or message; trace from the image's code. Commit nothing from `vendor/` or `swd/`.

## Checks

- `make -C firmware check test` (the header still builds).
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin chan-trace` the first time). Docs in commits of their own.
- Running record: write `docs/reports/chan-trace.md` at your first commit and keep it current (items done, a Next line), inside a command you run anyway.

## Done when

Report at `docs/reports/chan-trace.md` (at most 40 lines): commits, the fields named with their confidence, what stays unknown, the answers to the two guesses, what a device run would confirm (a channel written by the stock PC software read back field by field), Next.

## After

The coordinator merges `chan-trace` and starts `channels-proto`.
