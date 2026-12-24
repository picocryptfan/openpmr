# stock-cpl: the stock keeps a reflected-power coupling factor per band index, not UHSDR's 8

23 Dec 2026. Static, V3.7.6 (the image runs at `0x08020000`): read in the code, not checked on a radio. V3.7.2 has the same code, ids and band order (the meter tick at `0x08046696`, the tuner at `0x0805cfe4`); V3.7.7 and the TBR-119 and Q900 images have the same ids in the same order. The V3.7.2 layout is the same (`docs/reports/setup-trace.md` row 56-58: the same ids at `0x24016fee`-`0x24016ffb`, a byte per band at `0x24016fec` + band).

## What the stock does

- The meter tick (`0x08046e8e`-`0x08046f10`) reads one byte at `0x240185d8 + 0x2c + band index` (the SWR meter struct, `ts+0xab` the band index). It works out (byte - 100) / 10 dB (100.0 at `0x08047158`) and adds it to the reflected reading only. The forward reading gets 0.0 (`0x0804718c`). The tuner's SWR measure (`0x0805d80e`-`0x0805d862`) reads the same byte.
- The descriptor table (`0x080e8068`, 24-byte entries) points each id at one of those bytes:

| Band index | Band | Id | Default in V3.7.6 (range 1-250) |
|---|---|---|---|
| 0 | 160 m | 311 | 85 |
| 1 | 80 m | 93 | 85 |
| 2 | 60 m | 58 | 85 |
| 3 | 40 m | 94 | 85 |
| 4 | 30 m | 57 | 85 |
| 5 | 20 m | 95 | 85 |
| 6 | 17 m | 56 | 85 |
| 7 | 15 m | 96 | 85 |
| 8 | 12 m | 91 | 85 |
| 9 | 10 m | 92 | 85 |
| 10 | 6 m | 312 | 85 |
| 11-15 | above 6 m | 545, 586, 587, 582, 588 | 1 |

Band names for index 0-10 are from `docs/reports/setup-trace-4.md`. They also match UHSDR's names for the six ids the two share (311 160 m, 93 80 m, 94 40 m, 95 20 m, 96 15 m, 312 6 m).

- So ids 91 and 92 hold 12 m and 10 m. UHSDR calls them 2200 m and 630 m. Ids 56-58 hold 17 m, 30 m and 60 m (`docs/reports/eeprom-import.md` read them as UHSDR band memories).
- Above 6 m the stock has its own factors. Their default is 1 in V3.7.6, V3.7.7 and the TBR-119 and Q900 images, and 85 in V3.7.2. A default of 1 reads reflected power 9.9 dB lower than a factor of 100 would (worked out from the rule above).
- Between the ham bands it depends on the region. The three ITU lists have gaps, so there is no band and no factor there (26-28 MHz has a band of its own, id 545). With region ALL the bands meet: 60 m starts at 5.3515 MHz, so the 60 m channels below it use 80 m's factor, and 26-28 MHz uses 12 m's.

## What ours did, and the change

- Ours took the 8 ids by UHSDR's names into UHSDR's 8 slots and picked the slot from UHSDR's frequency ranges (`firmware/eepromcal/eepromcal.c`, tx-vu-2 and tx-vu-3). Ids 91 and 92 landed in the 2200 m and 630 m slots, which no PMR-171 band uses.
- So on 60 m the reflected reading took 40 m's factor, on 30 m it took 20 m's, and on 17 m, 12 m and 10 m it took 15 m's. The SWR shown and the SWR trip on those bands read with another band's factor.
- The change: `eepromcal_cpl_ids` follows the stock's band index (11 ids), and `eepromcal_cpl_band` gives that index, with the nearest band between bands (each edge is the middle of the gap). With region ALL the stock can use the other neighbour there, as above.
  - `Pmr171EepromCal_LoadTx` takes the 11 factors straight from the chip's image at every start, read only, as it does the BK4819 calibration and the FM PA levels. They don't go through the import table, which stays at 73 ids: it writes to our settings store, where 56-58 are UHSDR's frequency words for other bands.
  - A missing or out-of-range byte costs its own band only (refusal 59), on a chip with a blank type byte too. A radio that imported before this change needs nothing: whatever its store holds under these ids, the meter doesn't read it.
  - The one-time import keeps its rule for a blank type byte: any of its 73 ids out of range, the 8 factors among them, and nothing is imported, so TX is refused until it is.
  - The meter takes the factor from the glue (`Pmr171EepromCal_CouplingFactor`), no longer from UHSDR's `swrm.coupling_calc`, so `Pmr171EepromCal_UseCoupling` is gone.
  - Refusal 59 and the 50-150 rule are unchanged.
- Above 60 MHz nothing changes: no factor, and a key-up there is still refused (59). The stock's ids 545, 582 and 586-588 are not taken: our table ends at 60 MHz. V3.7.6's default of 1 is outside 50-150, V3.7.2's 85 is inside it.

## Tests

`test_eepromcal`: `test_cpl_held` (band index at each band and gap, the 11 ids in order), `test_cpl_factor` (each edge), `test_cpl_take` (12 m from id 91; 17, 30 and 60 m from their own ids). `test_cpl_image` (each of the 11 bytes missing or out of range costs its own band, on a typed chip and a blank one; every other id as the import has it). `test_cplload_glue` runs the glue's import and TX load over a store and a chip in memory: a new radio, and one that imported earlier with 56-58 in its store or without. `test_meters_glue` checks that the reflected reading follows the TX dial's factor.

## Not known

- Each unit's stored factors. CAT 0x59 GET reads the current band's.
- Whether any radio has one of the 11 bytes missing.

UHSDR's "Coupling Adj." menu items no longer reach the meter. That menu is gone from this radio, and a key-up needs the chip's factor anyway (59).
