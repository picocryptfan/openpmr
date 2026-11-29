# exp4-range: report

Running record. Brief: `docs/briefs/exp4-range.md`.

## Trace (stock app from the SWD backup, `tools/stock-ana.sh`, step `0x0806bc70`)
- Range table: 7 entries of (upper edge in MHz, case), multiplied by 1 000 000, in RAM at the step's literal; its start-up copy in flash reads (12, 0), (30, 1), (60, 2), (108, 3), (240, 4), (960, 5), (1675, 6). The step takes the first entry whose edge is above the frequency, or the entry whose case is 6, so case 6 runs from 960 MHz up with no top. Edges exclusive (`bhi`): 60 000 000 Hz is case 3. High for the code; medium-high that the flash copy is what the RAM table holds (the data-init source address is referenced once, the table literal only by the step, so no other direct writer found).
- Code helper `0x0805ef10(code, &a, &b)`: a = bit 1, b = bit 0; variant A (`+0x5cf`) 2 or 3 swaps codes 1 and 2, every other A value (0 included) leaves them. High.
- Cases 3-6 (60 MHz up) each write pins 9, 10 (code 2) and then pins 3, 2, nothing else; pins 11-12 are left as they were. Cases 0-2 write pins 9, 10, 12, 11 and never pins 2-3. Pins 2-3 appear nowhere else in the step; the TX tail writes 15, 7, 8 only. They depend on the frequency and variant A only. High.

| range (MHz) | case | pins 9, 10 (A 1 / A 2, 3) | pins 3, 2, A 1 | pins 3, 2, A 2, 3 |
|---|---|---|---|---|
| 60-108 | 3 | 1 0 / 0 1 | 0 0 (constant) | 0 0 |
| 108-240 | 4 | 1 0 / 0 1 | 1 1 (constant) | 1 1 |
| 240-960 | 5 | 1 0 / 0 1 | 0 1 (code 1) | 1 0 |
| 960 up | 6 | 1 0 / 0 1 | 1 0 (code 2) | 0 1 |

- Brief vs trace: none. Both earlier claims hold (pins 3-2 from 60 MHz up, 11-12 only below).

## Done
- `08f7141` `rfp_exp4`: `RFP_EXP4_BAND_UP` (pins 2-3) in the receive mask; rows from 60 MHz up write pins 7, 9-10, 3-2 only, below 60 MHz 7, 9-12 only; keyed by variant A and model identity as before. `test_exp4`: the expected rows gain pins 3-2; each of 12, 30, 60, 108, 240, 960 MHz at the edge and one Hz either side, plus 0, 1675 MHz and 4 GHz, on A 1-3 and model identities 0 and 7; hand-worked 145 and 435 MHz on A 1, 1296 MHz on A 2. On the old code the new test fails 82 checks. The old mask check (pins 2-3 never in the mask) now reads: pins 2-3 never below 60 MHz, 11-12 never from 60 MHz, 8 and 15 never; changed because the coordinator's decision changed, not weakened.
- `62e4dab` docs: `hardware-reference.md` expander 4 row, `pin-map.md` PH7/PH8 row.
- Defaults: variant A 0 or above 3 stays refused (the stock would use the unswapped codes on A 0); unchanged from before.

## Checks
- `make -C firmware check test`: 11 suites pass (on the working tree that became `08f7141`).
- On `62e4dab` (fork tree `b95671be`, unchanged): `tools/build-uhsdr.sh` bootloader 5 and firmware 40 warnings; firmware-pmr171 37, flash guard 59/59, layout, EEPROM and full pins ok (39 pins, every exception seen), both negative tests ok; firmware-pmr171-boot 4, layout and pins ok, every exception seen; firmware-pmr171-negtest 37, fails its pin check: 5 problems (2 PA9/PG4, 1 PD4, 2 PB13). No build gave up.
- The full ELF's `rows_a1` from 60 MHz up reads mask 0x068C, values 0x0280, 0x028C, 0x0284, 0x0288, as traced.
- `tools/pinmap/check.py`: 84/85 OVI40 pins (98.8%), IDR cases 3/3, pass. Panelsim: 5/5 scenes, 0 warnings.

Next: none here. The step's second argument (`+0x1f`) is the next job; SWD read of expander 4 at 70, 145, 435 and 1296 MHz when device hours are set.
