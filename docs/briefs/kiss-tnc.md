# kiss-tnc: the radio as a KISS TNC on USB and Bluetooth

Agent: pmr171-dev, Opus high (a path that keys TX from a program on a phone or laptop). Call budget 45, hard: about 8 for reading, 22 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 14:05 UTC by the coordinator. Building lane, both repositories.

## Why

Roadmap 60 and the coverage row "AX.25, KISS TNC": phone and laptop APRS and packet programs (APRSdroid, Xastir, YAAC, Winlink clients) talk KISS over a serial port or Bluetooth SPP. With the radio as a KISS TNC, they need no other modem or software. `firmware/packet/kiss.[ch]` is written and host-tested (`docs/reports/aprs-modem.md`); `aprs-tx` gave the radio a send path for a frame from a link through the TX check (`docs/reports/aprs-tx.md`).

Updated 15:15 UTC 30 Nov 2026: the base is `aprs-tx` after `aprs-tx-fix` (main `742e652`, fork `8ce6ad63`): the link-sent send is refused unless the audio goes through the FM branch, is time-bound (frame time plus 500 ms), ends on a frequency change, and is not built into the receive-only image. A KISS send takes that same entry; read `docs/reports/aprs-tx-fix.md` and `docs/reports/aprs-review.md` (findings 5, 7 and 9 stay open, not this job's). Config id for KISS TNC: 548, `EEPROM_FIRST_UNUSED` 549.

## Read only

- `docs/reports/aprs-tx.md`, `docs/reports/aprs-rx.md`, `docs/reports/bt-link.md` and `docs/reports/oproto-usb.md` (how USB and USART1 bytes are split between A5 CAT and our frames, sync `C3 5A`), `docs/protocol.md` § links and § control.
- `firmware/packet/kiss.[ch]`, `firmware/oproto/` (the per-port decoder), the fork's USB and Bluetooth byte paths and the APRS send glue `aprs-tx` added, by function.

## What to do

1. **The split:** on each port (USB CDC, USART1) a byte stream may also carry KISS: a FEND (`C0`) outside an A5 or `C3 5A` frame starts a KISS frame, kept per port, never mixing with the other two. Host tests: KISS, A5 CAT and our frames interleaved on one port; a FEND inside our frame's payload is not KISS; a KISS frame cut off by the port's idle gap is dropped and counted.
2. **KISS to the air:** a data frame on KISS port 0 goes out through the same path and TX check as `aprs-tx`'s link-sent packet. KISS has no control handshake, so it is off by default: a new setting KISS TNC (default off, config id after `aprs-tx`'s last) gates sending; receiving is always passed on. TX delay, persistence, slot time and TX tail from KISS commands set the channel access the beacon uses, within sane bounds, not stored. With `-DPMR171_RX_ONLY` every KISS send is refused (host test).
3. **Air to KISS:** each good APRS or AX.25 frame the radio decodes goes out as a KISS data frame on every port that has sent a KISS frame since it opened (no unasked bytes to a CAT program).
4. **Report** `docs/reports/kiss-tnc.md`, at most 45 lines: each item with its tests and commits, the config id, how a KISS frame reaches the TX check, what a device run would confirm (APRSdroid over Bluetooth sees a beacon decoded on the radio; with the owner at the radio and their OK, one frame sent), Next.

## Leave alone

No device calls. `firmware/txpolicy/`, the protocol's message set (no new message types), the web app. HF 300 baud and IL2P are later jobs.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings stay 37, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `kiss-tnc` is pushed in both repositories, with the checks passing (the worktrees and base commits are in the start message). Hand back at most 10 lines.

## After

The coordinator merges; the Opus xhigh read of `aprs-tx`'s key-up path covers this one too if they merge together.
