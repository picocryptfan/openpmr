# tx-hfpower: where the stock sets TX power (8 Dec 2026)
Brief `docs/briefs/tx-hfpower.md`. Static reading of the SWD dump's app (`tools/stock-ana.sh`, listing outside the repository, deleted). Main `38174e79`, fork `ef91c982`. Commits: `0d058c49` (`docs/hardware-reference.md` § TX DAC values, a TX power part), then this report. No device, no build, no code. `ts` = `0x2405d3a0`; no value from this unit.

## 1. The power setting (high for the code)
- Two bytes: S0 `0x24017014+0x2df` (0-20, power range `ts+0x128` 0) and S1 `+0x2de` (0-10, range 1); CAT 0x28 writes them (`docs/reports/bw-cat-trace.md`). `0x08048dd8` takes the one for the range, k = max(S-1, 0), kept at `0x24017014+0x2e2`.
- `ts+0x128` is the level index over the 2-entry table `0x080e6178`; both entries hold 0 mW, so the level only picks S0 or S1. Key-up (`0x08047642`) and level changes call `0x08045e78`, which calls `0x08045978(i, 0)` (UHSDR's power-level change and set-power-level).
- The menu handler for S0/S1 was not traced (only CAT and the readers): not known.

## 2. Readers in TX
- `0x08045978` sets float `ts+0x44` (UHSDR's tx_power_factor) = min(f, 0.55) and flags `ts+0x130` (power changed). The TX I/Q path multiplies both gains by it (`0x08039a86`-`0x08039a9c`, UHSDR's final I/Q gain: high for the multiply, medium that it is that routine); the sidetone level also reads it (`0x08036020`).
- HF, by variant A `ts+0x5cf` (set at start-up from expander 0 inputs, HWR "Variant bytes"): A 0-2: f = u16 `0x24017014+0x286+2i` / 100 x 0.55; A 2 alone (no VSWR scan) also x S0/20 or S1/10. A 3 and up: f = B[i][k] / 100 x 0.55, B = `0x2401756c + 20i + k`, no S/20 factor. B sits in the block `0x24017418` (0x2a8 bytes) kept at serial EEPROM chip address 0x1000 (read `0x0804a394`, written `0x0804a5f4`): a per-band, per-step calibration table. Which setting id the u16 row is: not identified.
- VHF/UHF (`0x0804ee70` true): power is DAC1 from `ts+0x27` (tx-power report) plus the BK4819; f there uses `ts+0x5d0`/`+0x5d6` and, for A 3, table A at `0x24017418 + 20i + k` (`0x08045bb2`-`0x08045c96`): not read to the end.
- `0x08049306` (a setup row) shows table A's entry x 0.5; `0x08047364` compares it at a key path: not read to the end.

## 3. Why the 10 W setting gives about 1 W
Not settled by the image. With A 2, S0 10 of 20 halves the I/Q amplitude, a quarter of the power if the PA were linear (not 1/20). With A 3 or more, the ratio is whatever B[i][9] and B[i][19] hold. To settle it (stock running, read only): `ts+0x5cf` (`0x2405d96f`); the u16 at `0x2401729a+2i` and the bytes `0x2401756c+20i+9` and `+19` for the 20 m band index i (`ts+0xab`); and `ts+0x44` (`0x2405d3e4`) keyed at both settings.

## 4. Ours against the stock
- Ours (fork `ef91c982`): tx_power_factor = pwr_adj[full or reference][band] / 100 (/400 below 8 MHz) x sqrt(mW / 5000) (`radio_management.c:406`, `:509`, reference 5000 mW at `:321`), capped 0.55 (`uhsdr_board.h:119`); the fold-back steps `ts.power_level` to the minimal level (`pmr171_txprotect_glue.c:145`); `firmware/txswitch` drives the DACs only (tx-power report).
- Same: the 0.55 cap, the I/Q multiply, key-up applying the level. Different: the stock has no sqrt and no /400; its step is S (0-20 or 0-10), not UHSDR's mW list; for A 3 the table B gives each step's level per band.
- A job to match: read A on this unit first (the sitting above); import B (and the u16 row) in the calibration import; on the PMR-171 HF path set f by the stock's rule for the unit's A, with our power steps mapped to S; keep the 0.55 cap, the fold-back (to S's lowest step) and every protection. Model-keyed (variant A in the model table), host tests on made-up tables.

## Next
The read-only stock sitting in §3, then the matching job in §4.
