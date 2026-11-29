# cat-stock: the stock's CAT command set traced, and our CAT module matched to it

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 29 Nov 2026 14:21 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 17 (`docs/roadmap.md`), release 0.2 (receive).

Split 29 Nov 2026 by size: item 1 (receive path, command table, bands) and the CAT table of item 4 run as `docs/briefs/cat-trace.md`; items 2-3 follow as a fix job built from its report; channels and USB as later trace jobs.

## Why

The goal says the stock PC software works unchanged over USB-C. `firmware/cat` speaks the stock's framed protocol (A5 A5 A5 A5, length, command, data, CRC), but it was rebuilt from the app side, not from the radio's own handler, and cat-glue left gaps: the band numbers 1..13, the 0x2E parameter block, the 0x2D meter, 0x39 spectrum and 0x27 device type replies, most levels, and where the stock keeps channels. This job reads the radio's own handler and closes what it can without a device.

## Read only

- `docs/reports/cat-glue.md` § Hook mapping, § Stubbed, § Next.
- `firmware/cat/` (`cat_proto.h` whole; `cat_dispatch.c`, `cat_status.c` by function), `firmware/channel/`, the CAT and channel tests in `firmware/test/`.
- `pmr171/`: the host side of the same protocol; open by function, and its tests.
- `docs/stock-firmware.md`: search "CAT", "USB-C", "channel", "band"; read those ranges only.
- Fork, branch `pmr171`: the CAT glue (`grep -rln cat_rx drivers/`), UHSDR's band table (`bandInfo`).
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000` (not `vendor/.../FW-NEW.bin`, which differs). Trace it with `tools/stock-ana.sh` (its header says how; it keeps the app copy outside the repositories).

## What to change

Worktree `~/Work/pmr171-wt/cat-stock`, branch `cat-stock` here, the fork at its `uhsdr/` on branch `cat-stock` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer):
   - the receive path: where frames are parsed, the CRC (polynomial, initial value, byte order) and what a bad frame does;
   - for each command 0x00-0x67 the stock handles: its data layout and its reply, compared with `firmware/cat` (match, mismatch, missing in ours, missing in the stock);
   - the band numbers and their edges; the 0x2E parameter block; the 0x2D meter, 0x39 spectrum and 0x27 device type replies; the model id command (0x67, setting 63);
   - where the stock keeps channels and its record layout (layout only: no values from this unit);
   - the USB device, traced only: which OTG core, the interfaces and endpoints (CDC and audio), the audio formats and rates in the USB and SDR output modes, the device's vendor and product ids.
2. `firmware/cat`: fix every mismatch, add the commands item 1 backs that have something to drive, and the band numbers as a table keyed by the model id (the TBR-119 and Q900 rule in `CLAUDE.md`). Host tests: each changed command's frame in and reply out, built in the test from item 1's layouts (no stock bytes), a bad CRC, the band edges.
3. Fork, under `PMR171_BOARD`: the glue gains the band mapping and the levels that have a UHSDR equivalent (RF gain, squelch, AGC, NR, NB, RIT and others item 1 backs). PTT stays on `RadioManagement_Request_TxOn` and the TX policy check; no power change beyond UHSDR's levels. Upstream targets unchanged.
4. `docs/stock-firmware.md`: the CAT command table in our own words; `docs/hardware-reference.md`: the USB lines.

## Leave alone

No device, no `openocd`, no flashing. TX keying and the TX policy check. Channel flash backing (a later job: report the layout only). USB audio and the USB descriptors (traced, not changed). `pmr171/`: change it only where item 1 proves a layout wrong, with its tests passing. `tools/panelsim/` must still pass. No channel, calibration or user-store values from this unit in any file, commit, test or message. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than its base; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin cat-stock` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cat-stock.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/cat-stock.md` (at most 80 lines): commits in both repositories, the command table's matches and fixes with confidence, the bands, what the fork now maps, the channel layout, the USB facts, what a device run would confirm, Next.

## After

The coordinator merges `cat-stock`, then the next item in `STATUS.md` § Pick up here.
