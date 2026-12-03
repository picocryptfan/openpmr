# rx-bandsel: expander 2 bits 3-4 in receive, as the stock (3 Dec 2026)
Main 5b8c91cf, fork 73b321b5 (branch `rx-bandsel` in both). Static trace with `tools/stock-ana.sh` on the SWD backup; no device.

## Trace of the stock's select routine `0x0806cfc4(kind, hz)`
- Callers: four call sites, all in two routines: the frequency set `0x08046fd4` (kind 3 on one path, 4 on the other) and `0x080462a0` (a mode/state routine, kind 4 and 3). No call from the PTT handler, start-up or band change directly.
- Model identity (+0x5a2) 0-2 with variant A (+0x5cf) 1: bits 3/4 picked by the band index (bit 4 on index 13-15, else bit 3) and bit 1 set high. Not ported: no row, nothing written.
- Model 3: a 4-bit code on bits 2, 1, 4, 3: below 71 MHz 0, 71-134 MHz 0xA, 135-174 9, 175-299 5, 300 up 6 (MHz as the whole part of hz / 1e6).
- Every other model and variant: bit 3 high while the whole MHz is 174 or less, bit 4 from 175,000,000 Hz, never both. Matches the records: 0x1848 at 7.1, 70, 145; 0x1850 at 435, 1296.
- The same call also sets expander 3 bit 2 (above 74 MHz, or 70 MHz on variant A 1) and bit 3 (kind 3): left as rfpath has them.
- The routine writes only on a change (two cached bytes).
- TX: the routine has no TX input; on model 6 the bits follow the frequency whatever the kind. Whether the PTT handler clears them on unkey (hardware-reference's row) was not settled in this budget.
- This unit: variant A 2 (row 0 input bits 6-7, per rx-deaf and `pmr171_rfpath_diag.variant`), model 6 by default (the PMR-171 guess, `CAT_MODEL_ID_DEFAULT`); so the 175 MHz split applies.

## Change
- `rfp_exp2_rx` (firmware/rfpath/rfp_exp4.c/.h): rows keyed by variant A and model identity: A 2-3 with model 0-2 and A 1-3 with model 4-7 split at 175 MHz (mask 0x0018); A 1-3 with model 3 the 4-bit code (mask 0x001E); A 1 with model 0-2 none.
- Fork `Pmr171RfPath_Exp4Rx` (run from `pmr171_rx_after_lo`, receive only) now also calls `expander_set(2, mask, value)`.
- Model 3's code moves bits 1-2, outside `expander_rx_band` (0x0018): `expander_set` refuses it, so model 3 still gets nothing until the allowance grows. Not this unit.
- TX path unchanged: no key-up or unkey write; the TX protect's PA-off clears bits 3 and 4 as before.

## Tests (main 5b8c91cf)
- `test_expander` new `test_exp2_band`: 1.9 to 1296 MHz on A 1-3, model 6 (0x1848 up to 174.999999 MHz, 0x1850 from 175); never both; every other TX-side bit unchanged; no TX glitch; bits 1-2 still refused; model 3 codes; no row for A 1 model 0-2. All pass; `test_exp4`, `test_rfpath` pass; `make check` "cores compile clean".

## Builds
`firmware-pmr171` (fork 73b321b5), run finished:
- `layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff`
- `eeprom check negative test ok: fails on the upstream fw-i40h7.elf`
- `pins check negative test ok: fails on the upstream fw-i40h7.elf`
- `eeprom check tool test ok: a failing nm and an empty name set both fail check 2`
- `bool order check: 159 PMR-171 files, 0 failing`
- `layout: bank 1 826916 B used, 90588 B free; sectors 8-9 217704 B`
- warnings line: `firmware-pmr171 rc=0 137s warnings=37 errors=0`
- (a usage line in the log is a stray extra call of the layout check with no ELF, after the build's own run)
- `firmware-pmr171-rx`: not run, out of the call budget (Next).

## On the radio
SWD `diag --label rx-14m074` at 14.074 USB on the new image: expander 2 should read 0x1848 (was 0x1840); at 435 MHz 0x1850.

## Next
- Coordinator: run `tools/build-uhsdr.sh firmware-pmr171-rx` once and check its layout lines (warnings 37, bank 1 free).
- Owner: flash the image (needs your OK), then listen at 14.074 USB and run the SWD row above.
- Trace the PTT handler's writes to expander 2 bits 3-4 on key-up and unkey; until then TX keeps today's behaviour.
- Model 3: widen the allowance to bits 1-2 for that model once traced on such a unit.
