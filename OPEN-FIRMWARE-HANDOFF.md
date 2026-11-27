# Open-firmware handoff

Written 2026-11-27 for whoever (or whichever session) picks up the firmware build next.
Living status: `STATUS.md` (this file is the original brief, kept as written). Read this file plus `docs/hardware-reference.md` — that's the complete
technical brief, no other background needed.

## Goal

Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware
family), based on UHSDR, that runs 100% of the hardware and ships with **TX unlocked by
default** — no region lock, no out-of-band restriction, no model lock. That's the whole
goal. Not a compliance project, not altruism — a working, open firmware for this radio
that transmits wherever the hardware can, out of the box.

(The GPLv3 compliance letters in `compliance/` are a separate, parked track. Not part of
this work. Ignore them.)

## What we have

- `firmware/cat/` — CAT protocol framing + command dispatch, reconstructed, portable
  C11, no hardware dependencies, self-tested (`make check`, `make test`).
- `firmware/channel/` — channel memory manager, same state: reconstructed, self-tested.
- `pmr171/` — host-side Python control library; reference implementation, frames
  byte-identical to the above.
- `docs/hardware-reference.md` — the complete technical reference: flash
  map, peripheral map, the config-storage mechanism, the exact TX-lock logic to not carry
  forward, what's fitted vs. not fitted on this specific unit.
- A full backup of the current stock firmware pulled from a real unit via SWD
  (`swd/dump-*/flash_2M.bin` — gitignored, local only, never committed: proprietary code
  plus this specific unit's own EEPROM data).
- Working SWD access to this exact hardware: ST-Link V2, header `P6`, full pinout
  documented, confirmed working. `openocd` installed and working on this machine.

## What we don't have

- Any bootable UHSDR build for this board — no board support package beyond the
  peripheral map in the hardware reference.
- Reconstructions of: Ethernet/LwIP integration, Bluetooth AT-command glue, GPS/GNSS (if
  fitted — unconfirmed on this unit), compass/IMU driver (if fitted — unconfirmed), DMR
  voice (vocoder chip not located, possibly an external module, UART unknown), RF-side
  band-filter switching and PA control.
- Confirmation of whether GPS and compass are actually populated on this specific board.
- Not needed at all for this unit: touchscreen driver, cellular modem driver — confirmed
  not fitted.

## Next steps, in order

1. Clone UHSDR, confirm the fork point for an H7/OVI40 board target, get a minimal build
   running — establishes the toolchain before anything board-specific.
2. Wire in the existing `firmware/cat/` and `firmware/channel/` modules.
3. Build the board support package: pin mapping (start from the peripheral map in the
   hardware reference, confirm against real hardware via SWD as needed), display driver
   (`ST7789V`-class), RF control (band switching, PA).
4. Implement frequency/TX control with no region lock, no out-of-band check, no model
   lock, by design — this is the one thing that must not be a port of the stock logic.
5. Confirm what's actually fitted on this unit (GPS, compass) before building drivers for
   them; add DMR once the vocoder module/UART is identified.
6. Test against the real hardware — SWD is already working.

## Standing rules (same as the rest of this repo)

Read `CLAUDE.md` for the project's own rules (commit identity, what never gets committed,
git push behaviour) — they apply here unchanged. Short version: never commit anything
under `vendor/` or `swd/dump-*/`; commit identity is `trashphyer <trashphyer@pm.me>`; push
from inside a session is classifier-blocked for destructive actions (force-push, history
rewrite, branch delete) — do the git work, hand over the exact command.
