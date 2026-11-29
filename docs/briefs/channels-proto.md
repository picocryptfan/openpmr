# channels-proto: every channel field over the open protocol, and the web app's full channel editor

Agent: pmr171-dev, Opus high. Call budget 55, hard, host only: about 5 for chan-trace's corrections, 12 for the protocol and its three codecs, 6 for the mapping, 18 for the web app, the last 14 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:54 UTC by the coordinator. Owner's request (29 Nov 2026): "make sure we have a channel programming built in". Owner's decisions: `STATUS.md` § Decisions in force. Roadmap 17, 47, 49; `docs/coverage.md` rows "settings and channel backup", "repeater directory import".

## Why

MEM (0x60-0x62) carries one tone, no DCS, no power, no TX off, no DMR fields and no count, so the web app's Memories view can't do what programming software does (`docs/reports/scan-memories.md` § MEM gaps). This job adds channel messages that carry every field `chan-trace` named, and turns the Memories view into a full channel editor with backup and restore, so the radio and a browser replace the programming software.

## Read only

- `docs/reports/chan-trace.md` and `docs/stock-firmware.md` § Channel record (the fields), `docs/reports/scan-memories.md` (all), `docs/protocol.md` (all), `docs/reports/open-protocol.md` § Choices.
- `firmware/oproto/` (codec, `vectors.json`), `firmware/memmap/`, `firmware/channel/channel_manager.h`, `pmr171/pmr171/oproto.py`, `web/` (open by function: `oproto.js`, `memories.js`, `demo.js`, `app.js`), `web/README.md`.
- `~/claude-guides/claude-style-guide/STYLE.md` in full before changing the page.

## What to change

Worktree `~/Work/pmr171-wt/channels-proto`, branch `channels-proto` (the coordinator makes it and sets the commit identity). No fork changes.

First, the corrections `chan-trace` found (`docs/reports/chan-trace.md`, added 29 Nov 2026 23:21 UTC): `channel_manager.h`'s name offset (the name is record 0x03, block 0x27, not 0x20) and its swapped `rx_ctcss` and `tx_ctcss` names, with whatever in `firmware/channel` and `firmware/cat` reads them, and `memmap`'s tone table (the stock's 55 tones with 0 as off, as UHSDR's table: the 50 standard ones plus 150.0, 213.8, 221.3, 237.1 and 245.5 Hz), each with a host test that would have caught it. The CAT 0x40 and 0x41 wire formats stay as they are. Power, step, offset, TX off and skip are not in the stock's record: carry them in the protocol and the web app as our own fields, stored in `channels-store`'s per-channel extension if it merged before you (its report gives the layout), else kept by the demo only and marked as not stored yet. Our skip bit moves out of the stock's flags word into that extension.

1. Protocol 1.1 in `docs/protocol.md`, with MEM kept as it is for 1.0 clients: a channel-info request and answer (channel count, name length, the fields this model supports, its limits: frequency ranges, power levels, the tone and DCS tables); a range read (first, count) answered by one frame per channel and an end frame, so 1000 channels take one request; a channel set answered by the channel as stored. Fields go as tagged values, so a model sends only the fields it has, a client keeps tags it doesn't know, and the TBR-119 and Q900 fit later; one tag carries the model's unnamed bytes, so a backup restored to the same model gives back the same record. Ids from the free ones in 0x60-0x6F; capability bit 9. The codec in `firmware/oproto` (C), `oproto.py` and `web/oproto.js`, all three tested against new vectors in `vectors.json`, good and bad.
2. The mapping: `firmware/memmap/` gains the channel messages to and from `channel_manager`'s record both ways: fields not sent kept as stored, out-of-range values refused whole with ERROR 3, limits from the model's table. Host tests both ways, including a full record round trip through the unnamed-bytes tag.
3. The web app: the Memories view becomes Channels. One range read fills a table of every field (the DMR fields shown for DMR channels); edit in place; select rows and set tone, power or skip on all of them; move, insert, copy and clear; sort and filter (in use, band, mode); write back only the channels that changed. CSV with every column in our layout; CHIRP's generic CSV import and export (DTCS now carried; what CHIRP can't hold is named on export). A backup file (every channel, JSON, the model id and a checksum) and a restore that lists what will change before it writes. A 1.0 radio still works through MEM. The demo radio speaks the new messages with the full field set. Node tests: a range read, a bulk edit, a move, a CHIRP round trip, a backup and restore with its change list, a bad row refused, a 1.0 radio through MEM.
4. `docs/roadmap.md` 17, 47 and 49 and the coverage rows' notes point to the report.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. MEM's layout, the stock CAT's 0x40 and 0x41 wire formats, `firmware/channel`'s record layout beyond the corrections above. Copy no code or text from CHIRP or any other project; no outside libraries or downloads; nothing published. Commit nothing from `vendor/` or `swd/`, no values from this unit.

## Checks

- `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`, `node --test web/test/`, `timeout 120 node tools/web-smoke.js <out dir in your job's tmp>` with one channels check added (blur focus after its clicks).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin channels-proto` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/channels-proto.md` at your first commit and keep it current (items done with their commits, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/channels-proto.md` (at most 50 lines): commits, each item with its tests, the message ids and tags, the codec's size on M7 -Os, the page's new size, what the owner can try in the demo, what the fork glue needs (the dispatch calls, capability bit 9), Next.

## After

The coordinator merges `channels-proto`; `channels-store` wires its messages on the radio.
