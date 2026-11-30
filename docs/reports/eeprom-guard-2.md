# eeprom-guard-2: the store-byte guard

Job of 30 Nov 2026 (UTC), Opus high, branch `eeprom-guard-2` from `4f095ef`. No fork change, no device calls.

## What the stock does (FW-NEW.bin, read with capstone)
- Boot init `0x0806e1a0` (called from `0x080955de`) is not a load. It sets the store byte (`0x2405D3A0 + 0x24E`) to `0xFF` (flash store), or `0x05` when the bus set-up fails, probes the chip type into `+0x24D`, and checks that type's "usable" flag in the 12-byte probe table at `0x080eb2a4`. If usable, after a signature check (`0x0806e698`) it sets the byte to `0x00`. It never copies the chip into the cache. So `0x00` on a running radio is the normal state, and the device's `00`/`00` in device-run-1 step 3 is what the stock should show.
- The copy `0x0806e200` reads `0x49A` bytes from chip address 0 into `0x2405D994`, then sets cache byte 0 to the type, byte 1 to the store byte at that moment, and the store byte to `0xAA`. Its only caller is the save `0x0804a440`, and only when the byte is `0x00`, so byte 1 of a stock copy is always `0x00`. The write-back `0x0806e234` writes `0x498` bytes from cache byte 2 to chip address 2 and sets `0x00` again on success. As in UHSDR.
- Single settings: read `0x0806e0f8` and write `0x0806e148` go to the chip when the byte is `0x00`, to the cache at `0xAA`, and to the flash store at `0xFF` (read also at `0x10`). Outside a save, writes go straight to the chip, so the cache lags behind it. The save's later block writes (chip `0x1000`, `0x1800`, `0x2000`) go straight to the chip through `0x0806e25c`.
- Usable types in the probe table: 13, 15, 16, 17, 18, 19 (entries 0-19; 14 is listed but not usable). One more store-byte write at `0x080954f2`, in the start-up code before the init call; the init then overwrites the byte in every path.
- So the cache holds the chip's first `0x49A` bytes only as of the last save since power-up. Before any save it holds whatever start-up left there (a guess: zeros, if it's in zeroed RAM); the header check below refuses that.

## What changed
- `61fbec6` `tools/swd/run.py` `decode_eeprom`: the store byte must read the same twice and be `0x00` or `0xAA`; `0x05`, `0xFF`, anything else or two values give exit 2, each with its reason. The two cache reads differing still gives exit 3 (checked before the header). Then the header: byte 0 in the usable types, byte 1 `0x00`, else exit 2. The summary adds the store state and the header's type, no other values.
- `61fbec6` `tools/swd/test_run.py`: saved at `0x00` and at `0xAA`; refused at `0x05`, `0xFF`, `0x10`, `0x00` then `0xAA`, `0xAA` then `0x00`; header refused for type 0, type 14 and byte 1 `0xAA`; a changing cache gives exit 3 (unchanged test).
- `d172ed8` `test_read_rows_never_halt_or_write` failed on `61fbec6` (exit 2: its cache had no valid header). Its setup now writes a valid header; the assertion is unchanged.
- Docs commit (after `d172ed8`): the `eeprom-cache` row in `docs/device-runs.md`, a correction line under the store line in `docs/reports/calib-format.md`.

## Checks on `d172ed8`
- `tools/swd/test_run.py`: 53 passed. `pmr171/` pytest: 32 passed. `run.py eeprom-cache --help`: exit 0, no probe.

## Docs made out of date (not changed: outside the brief)
- `docs/device-runs.md` line 100 ("what the stock reads at boot") and line 105 ("the copy is written once at boot"): the copy is made at a save, not at boot.
- `docs/reports/calib-format.md` line 53 ("The store byte (expect `0xAA`)").

## For the re-run
- On a radio that hasn't saved since power-up, expect exit 2 on the header. A stock save fills the cache; what starts one on this radio (menu save, power-off) is not traced. Checking that is the next step before the re-run.

## Next
- Coordinator merges, then re-runs `eeprom-cache`, `verify-app`, `gpio --label rx`.
