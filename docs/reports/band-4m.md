# band-4m: 70.0 to 70.5 MHz as a band

Branch `band-4m` from `b072ca027`. No radio, no key-up, no firmware build. Code `643b7401c`, changelog and manual `facbcc9a3`, tests `06067f404`.

- 4 m is in Region 1's plan, the BAND list (Region 1 only), the FT8 and WSPR dials and the drive's calibration lookup.
- Filters and Regional still refuse it: its Filters row is built but held by `TXP_4M_TX` 0 (`firmware/txpolicy/txpolicy.h`) until the bench rows below are read.
- One change on the air: **Wide open with Region 1 now finds a drive row at 70.0-70.5 MHz**. Before, the drive lookup had no slot there and refused. Wide open with no region or a Region 2 one had a slot already.

## The stock (V3.7.2 image, read locally; the brief differs here)
- The slot named "4m" (index 11) is not 70 MHz: 26-28 MHz in the three ITU lists, 74-118 MHz in ALL and AIR. Its calibration must not be used at 70 MHz.
- 70 MHz itself is index 14 (named "23cm", 70-74 MHz) in the ITU 2 list and index 10 (6 m's, 50-74 MHz) in ALL and AIR. ITU 1 and ITU 3 have no 70 MHz band, so the stock refuses it there. A stock image sold with 4 m enabled may hold other lists: not known, none was seen. V3.7.7's lists match (`stock-377-4.md`).
- PA: PB1 (HF) in every list that has it. CAT can't select index 11 (`cat-trace.md`).

## The path at 70.0-70.5 MHz
| | Table A above 1 | A 1 |
|---|---|---|
| Low-pass relay below 70 MHz / from 70.000000 | 6 / 7 | 6 / 6 |
| Band-pass entry | 7 (label 50-70) | 7 |
| Expander 3 bit 2 | low (rises above 74 MHz) | high from 70 MHz; not written on models 0-2 |
- The switch point itself takes the upper relay, as the stock's rule does. Both relays have their next switch point at 108 MHz; the second harmonic is 140 MHz. The band-pass label ends at 70 MHz, so the band is just above it: its loss there is not known.
- Bit 2 is thought to pick the HF or V/UHF path or antenna (a guess in `hardware-reference.md`). On A 1 it changes at 70 MHz while the HF PA is keyed: which socket 4 m leaves by is not known.

## A key-up at 70.2 MHz, both variants
| TX range | Before | Now | With `TXP_4M_TX` 1 |
|---|---|---|---|
| Filters, any region | Outside Filters | the same | goes on |
| Regional, Region 1 | Outside Filters | the same | goes on |
| Regional, other regions | Outside Filters | the same | Outside Regional |
| Wide open, Region 1 | no drive row: refused | slot 10, never above slot 14 | the same |
| Wide open, no region / Region 2, Canada, US | slot 10 / slot 14 | the same | the same |
| Wide open, Region 3 | no drive row: refused | the same | the same |

## Source for the band
IARU Region 1 VHF Handbook 10.03 (iaru-r1.org, February 2026), "70.0 - 70.5 MHz Band plan"; its note ECA9 names 69.9-70.5 MHz, all or parts, country by country. It has no list of countries, so the row is the whole band plan and the country list is not known here. Dials: WSJT-X `models/FrequencyList.cpp`, Region 1: FT8 70.154, WSPR 70.091. It has no FT4 row there, and JS8Call has no 4 m dial: none added.

## Protections
- The meter is **not** the same as on 6 m: the stock's coupling table ends at 60 MHz, so 70 MHz uses UHSDR's default factor. The watt limit and the trip's power floor use that figure; nothing is measured at 70 MHz, so its error is not known.
- SWR trim: none on Region 1 (the reading is used as it is; a trim only lowers it).
- The "10 m and 6 m TX" stray-signal guard does not cover 4 m. SSB, CW and AM go through the same IF path there; what they send beside the carrier is not known.
- FM from 28 MHz uses the BK4819, 70 MHz included, as the stock. Its level now comes from the drive's slot on Region 1.

## Tests (`06067f404`, host, capped)
`test_band4m` with the flag 0 and 1 (every variant, range, region, mode and edge), txpolicy, uimodes, swrsweep, txpath, uikeys, tuner, txc_glue, spur, eepromcal, txswitch: all pass. ARM syntax: 181 files, 0 errors. Twelve rules undone once each: 12 caught.
- Existing tests changed because the tables grew: `test_txpolicy` (plan pin, count outside the bound), `test_uikeys` (row counts), `test_uimodes` (4 m asked on Region 1), `test_swrsweep` (4 m checked as refused).
- Not covered by a host test: the glue line that sets `band_4m` from the region, and FM's slot choice (the stub gives one index for both).

## Not done
- The app's FT8 menu and the radio's scan, S-meter and channel tools were not extended or checked for 4 m. The FT8 menu has no region to pick by. Tuner, tuner memory, spots, log and contest lists had 4 m already.
- With no region set, FT8 and WSPR opened while tuned to 70.0-70.5 MHz go to the 4 m dial (the rule every region row follows).
- Watts: slot 14 has top 0 (not measured), and slot 10 is shared with 6 m. **When 6 m is measured, `tops` row 10 in `firmware/pwrtab/pwrtab.c` would claim 4 m too**: look 4 m up apart first. On `batch-12` the same table, and `Pmr171EepromCal_PwrShow` (`WATTSET_SHOW_ABOUT`), are the lines to check at the merge; how it treats a top of 0 was not read.

## Bench rows before `TXP_4M_TX` goes to 1
Each needs a load on the socket in use and the operator's own OK; who can run them is for the owner.
1. Receive at 69.99 and 70.01 MHz: expanders 3 and 7 against the table above; which socket hears a generator.
2. Lowest step, CW, 70.2 MHz: which socket has power, on an A 1 and an A above 1 board.
3. Watts on a meter against the radio's, steps 1, 5, 10 and up, stopping at 5 W.
4. Harmonics at 140 and 210 MHz and stray signals near the carrier: CW, SSB, then FM.
5. SWR read into 50 ohms and a known mismatch; the trip acts.
Then set the flag, and change `test_txpolicy.c` lines 54 and 220 (70 MHz listed as outside, 9 rows).
Build line for the queue: `fw band-4m test_band4m test_band4m_on test_txpolicy test_uikeys test_uimodes test_swrsweep test_txc_glue`
