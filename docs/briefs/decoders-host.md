# decoders-host: NavTex, DSC and Hellschreiber receive as portable modules, host-tested

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 6 for reading, 36 for code and tests (about 14 NavTex, 12 DSC, 10 Hell), the last 13 for sizes, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 10:18 UTC by the coordinator. Host only: no fork, no device, no `tools/build-uhsdr.sh`.

## Why

The owner's measure of done is every ham radio mode and need met by the radio and a phone or laptop, with no other software (29 Nov 2026; `docs/coverage.md` rows NavTex/DSC and Hellschreiber, roadmap 78). `docs/reports/coverage-design.md` puts small decoders on the radio ninth of its ten. They are small, always-on decoders, so they live outside the mode arena.

## Read only

- `docs/reports/aprs-modem.md` and `firmware/packet/` (our own FSK modem: its style, its test table and its `packet-size` target; reuse its demodulator where it fits).
- `docs/reports/ft8-host.md` § Decode table and § Sizes, for the form of the tables.
- `firmware/Makefile` (how `packet-table` and `packet-size` are built), `firmware/README.md`.
- The public specs, from memory or the web: ITU-R M.476 and M.625 (NavTex's SITOR-B and its 7-bit code), ITU-R M.493 and M.541 (DSC), Feld Hell's timing. Our own code from the specs; nothing copied from fldigi or other GPL decoders.

## What to do

Each module portable C11, no allocation, float or 16-bit audio in at 12 kHz (the SSB path) and, for VHF DSC, 48 kHz FM audio (the packet glue's tap); text or pixels out through a callback.

1. **`firmware/navtex`:** SITOR-B at 100 baud, ±85 Hz around a set audio centre (default 1000 Hz for 518 kHz in USB at 517 kHz dial, say which), the 7-bit 4B3Y code, time-diversity repeats merged (an error in one copy is filled from the other), the phasing signals, ZCZC/NNNN message framing with B1-B4 parsed (station, subject, number). Host tests: clean message, white noise to the point of failure, one copy of each character lost, a missing NNNN timed out.
2. **`firmware/dsc`:** MF/HF at 100 baud (1615/1785 Hz) and VHF channel 70 at 1200 baud (1300/2100 Hz on FM audio), the 10-bit symbols with their check bits, the dot pattern and phasing, the DX/RX time diversity, the format specifiers and the common call types (distress, all ships, individual, group, geographic area), the MMSI and position fields, the ECC check character. Host tests: each call type, noise, a bad ECC refused.
3. **`firmware/hell`:** Feld Hell receive at 122.5 baud, columns of 14 pixels into a caller's buffer with a set slant correction, and send from a built-in font (a column stream for the TX audio path; no key-up here). Host tests: a text sent and received back, timing off by ±1 %.
4. **Tables and sizes:** a `decoders-table` target (characters right against SNR for NavTex and DSC, as `packet-table` does) and a `decoders-size` target (M7 -Os code and RAM per module).
5. **`docs/coverage.md`** rows and roadmap 78 point at the modules (status built on host), and **`docs/protocol.md`** gets a proposed message for decoded text (one for all three), marked proposed: the glue job adds it.
6. **Report** `docs/reports/decoders-host.md`, at most 50 lines: each module with its tests and commits, the tables, the sizes, what the fork glue needs (the audio taps, a main-loop poll, the screen and link outputs), Next.

## Leave alone

The fork, `firmware/oproto`, `firmware/arena`, `firmware/ft8` and the web app: `ft8-rx` runs meanwhile in them. If you need a shared helper from `firmware/packet`, move nothing: call it or copy the small part with a note. WeFax (roadmap 78's fourth) waits for its own job.

## Checks

- `make -C firmware check test`, the new suites included; `make -C firmware hamlib`; `make -C firmware decoders-table decoders-size`. Give each run a `timeout` that covers a busy machine (900 s or more): other jobs build meanwhile.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin decoders-host` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/decoders-host.md` at your first commit and keep it current, with a Next line holding the exact next step. Commit it docs-only and push it in the same command as each commit.

## Done when

All checks pass on the final commits. Branch `decoders-host` is pushed: worktree `~/Work/pmr171-wt/decoders-host` from local `master` (`c6ba0d7` or later). Hand back at most 10 lines.

## After

The coordinator merges `decoders-host`; the fork glue follows after `ft8-rx` is merged.
