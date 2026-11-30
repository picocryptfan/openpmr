# aprs-tx: APRS position beacons and link-sent packets on 1200 baud FM, through the TX check

Agent: pmr171-dev, Opus high (a path that keys TX with no hand on the radio). Call budget 50, hard: about 8 for reading, 26 for code and tests, 7 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 13:45 UTC by the coordinator. Building lane, both repositories.

## Why

Roadmap 60 (`docs/roadmap.md`) and the coverage row "APRS on air, 1200 baud": the radio receives APRS (`docs/reports/aprs-rx.md`) but can't send. The pure parts exist in `firmware/packet` (`aprs_pos_build`, `aprs_frame`, `hdlc_tx_build`, `afsk_mod_render`); the GPS gives the position (`docs/reports/gps.md`). The owner wants the radio and a phone to replace any other APRS software.

## Read only

- `docs/reports/aprs-rx.md`, `docs/reports/aprs-modem.md`, `docs/reports/ft8-tx.md` (how a send keys TX through the TX check and feeds its audio), `docs/reports/tx-policy.md` (the check order), `docs/reports/send-fixes.md` (stops need no control; TX settings re-checked while keyed).
- `firmware/packet/`, `firmware/txpolicy/` (read only), `docs/protocol.md` rows 0x98 and § control.
- The fork: `pmr171_ft8_glue.c` (its send and audio part, by function), `pmr171_decoders_glue.c` or wherever APRS receive is fed, `pmr171_gps_glue.h`, `ui_configuration.[ch]` (how config ids were added at the end).

## What to do

1. **The beacon, pure part** (in `firmware/packet`, host-tested): a scheduler with an interval (0 off, else 1-60 min), the first beacon a few seconds to 30 s after it's turned on, no beacon without a position (GPS fix, or none sent), a hold-off while the channel is busy (DCD) up to 10 s then skip that turn, and the frame built from the station call (FT8 STATION's callsign, one call for the radio), an SSID, a path and a symbol. Tests: interval, first delay, no fix, busy hold-off and skip, the frame's bytes against a known-good vector.
2. **Fork glue**: in FM only, the AFSK 1200 samples into the TX audio path the way FT8's tones go; key-up through the same entry and the same TX check as FT8's send, so TX lock, the TX range, the hardware bound and every protection apply; unkey at the frame's end. A refused key-up skips that beacon and is not retried in a loop; a trip, the TOT, a mode change away from FM or turning the beacon off ends it at once. With `-DPMR171_RX_ONLY` every beacon is refused (a host test shows it). New config ids from 544 at the end (no existing id or default changes): APRS BEACON interval (default 0, off), SSID (default 9), path (none, WIDE1-1, WIDE1-1,WIDE2-1; default WIDE1-1), symbol (a short list; default car). Menu rows at the end of the PMR-171 group. Say in the report which ids you used.
3. **Link**: a PACKET (0x98) sent to the radio with flags bit 0 set asks it to send that frame on FM; it needs control and passes the same TX check; the radio answers with a PACKET record of what it sent, flags bit 0 set. A stop (PTT off) ends it as any send. C, Python and JS codecs, vectors, `docs/protocol.md`'s row and control column. The web app gets a "Beacon now" button and a message box only if calls remain; otherwise say so under Next.
4. **Report** `docs/reports/aprs-tx.md`, at most 50 lines: each item with its tests and commits, the new config ids and defaults, how a beacon reaches the TX check, the warnings, what a device run would confirm (with the owner at the radio and on their antenna: one beacon heard by another receiver, a refused beacon with TX lock on), Next.

## Leave alone

No device calls. `firmware/txpolicy/`'s checks and their order, the PA and bias code, FT8's clock (`gps-clock` changed it). `stop-fixes` runs meanwhile in `firmware/ft8/fx_run.[ch]`, the fork's `pmr171_ft8_glue.c` and `firmware/oproto/oproto.c`'s TEXT_SEND check: read the FT8 send and audio code as the pattern but put the APRS send in its own fork glue file, and touch `oproto.c` only for PACKET. HF 300 baud and messages with retries are later jobs. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `aprs-tx` is pushed in both repositories, with the checks passing (the worktrees and base commits are named in the start message). Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh read of the beacon's key-up path before an image with it is flashed.
