# aprs-rx: APRS and AX.25 packets received on the radio, on its screen and on the link

Agent: pmr171-dev, Opus high (fork glue in the main loop and a new link type). Call budget 45, hard: about 7 for reading, 20 for code and tests, 8 for the builds, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 11:51 UTC by the coordinator. Building lane, both repositories.

## Why

APRS is the packet mode most hams use, and the PMR-171 covers 2 m. `aprs-modem` (`docs/reports/aprs-modem.md`) built and host-tested our own AFSK 1200 modem, AX.25, KISS and APRS cores in `firmware/packet`, with the glue left as its Next. `decoders-glue` (`docs/reports/decoders-glue.md`) has since put an audio tap, a ring and a DECODER setting on the radio. The owner wants every ham protocol covered by the radio and a phone or laptop with no other software (`docs/coverage.md`, the APRS and AX.25 rows).

## Read only

- `docs/reports/aprs-modem.md` (50 lines), `docs/reports/decoders-glue.md` (all), `docs/protocol.md` § 2 and the 0x90-0x97 rows.
- `firmware/packet/`, `firmware/decrx/`, `firmware/oproto/` (how 0x94 DECODE was added: C, `vectors.json`, Python, web), and the fork's decoder glue and DECODER menu item. Open by function.

## What to change

Worktree `~/Work/pmr171-wt/aprs-rx`, branch `aprs-rx` here from local `master` (`bf618d4` or later), the fork at its `uhsdr/` on branch `aprs-rx` from local `pmr171` (`489cf871` or later) (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. **Receive:** APRS as a new DECODER choice (after HELL, so stored values keep their meaning; no new config id), fed from the FM audio tap through `decrx` at the rate `aprs-modem`'s decode table found best. Each good frame goes to UHSDR's text box as one line (`SRC>DEST,PATH:info`, cut to fit) and to the link. Nothing is fed during TX or a pending key-up, as the other decoders. A host test feeds a synthetic AFSK 1200 signal through the same `decrx` path the glue uses and gets the frame back.
2. **Link:** 0x98 PACKET, R: u8 port (0 the radio's RF), u8 flags, then the AX.25 frame without its FCS, to the payload's end. In the C, Python and web codecs, `docs/protocol.md` and `vectors.json` (good and bad vectors; update the counts the web and Python tests hard-code). A cap bit of its own.
3. **Web app:** a packet list in the decoder view: time, from, to, path, and the info field as text; for APRS positions (plain and compressed, not Mic-E) the latitude and longitude. The demo pushes a made-up packet now and then, with a callsign that is clearly not real. Tests in `web/test`.
4. **Report** `docs/reports/aprs-rx.md`, at most 40 lines: each item with its tests and commits, RAM and flash added, the warnings, what a device run would confirm (an APRS frequency in FM: packets on the screen and in the web app; no ring overruns with FT8 on), Next (Mic-E, the station list, beacon TX through the TX check, KISS on USB).

## Leave alone

- No sending: no beacon, no digipeater, no TX code. No device calls, no `openocd`. No config ids.
- `send-hold` runs meanwhile in the fork's PTT handler, VOX glue and FT8 glue: keep out of those files.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`; the web tests (`node --test web/test/`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (`send-hold` builds too). The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin aprs-rx` the first time).
- Running record: write `docs/reports/aprs-rx.md` at your first commit and keep it current, committed and pushed inside a command you run anyway.
- Past about 150k tokens of context with work left: commit, push, list what's left in the report and stop.

## Done when

Branch `aprs-rx` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
