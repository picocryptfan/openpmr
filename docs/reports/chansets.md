# chansets-1: channel sets in the tester build

Running record; Next at the end.

## Blocks (record index; the list shows index + 1)
- CB 800-839, marine VHF 850-929, 2 m and 70 cm 940-959, MURS 960-969, FRS and GMRS 970-999 (`firmware/chansets/chansets.h`).
- Channels per region (CB, marine, ham, MURS, FRS/GMRS): none 40/66/17/5/30, ITU 1 40/59/9/0/0, ITU 2 40/59/9/5/30, ITU 3 40/59/17/0/0, Canada 40/66/9/0/30, US 40/66/9/5/30.
- No channel is marked receive only (owner, 5 Dec 2026): marine 70, 87B, 88B, WX1-WX7 and the ISS downlink are ordinary channels; TX follows the TX range setting.

## Done
- e17e6ba6 (main): `firmware/chansets/` tables and loader (`chansets_load`, writes through `chan_write_record`), `test/test_chansets.c` (69 checks: brief's anchors, counts per region, blocks apart, names, range 0.1-2000 MHz, first-start keep, menu replace and clear, a refused store).
- cef72719 (fork): first-start load after the stock import or on a blank store (`Pmr171Chan_FirstSets`, after `chan_init`); menu row "Load Channel Sets" under Import Channels, DEFLT to run, refused in TX, replaces the five blocks only (slots with no channel for the region are cleared); link action list refuses it; enum id appended at the end.
- Defaults chosen: FM voice, marine and GMRS repeater pairs use WFM (the stock's 5 kHz deviation); FRS 1-22, MURS 1-3 and CB in ITU 1 use NFM. ITU 3 gets both ham lists. Canada gets the US marine plan.

## Less than sure
- Marine 87 and 88 as simplex 157.375 and 157.425 (ITU's current plan, as I recall it); US/Canada A list (01, 03, 05, 07, 18, 19, 21-23, 61, 63-66, 78-83, 88); Canada's own differences (04A, 62A, 21B, 83B) not modelled.
- ITU 1 extras 145.525, 145.550, 433.450 and NA extras 146.550, 146.580, 446.500 (common simplex, not calling).

## Checks
- Builds on fork cef72719: firmware-pmr171 warnings 37, bank 1 79052 B free, layout ok; firmware-pmr171-rx warnings 37, bank 1 136164 B free; both: firmware 38, bootloader 5; no bool order FAIL; flash guard 59/0.
- `make check test` on e17e6ba6: stopped at the budget after about 13 min, no FAIL so far (chansets 69/0, busy 0/1055, arena, si5351); not complete, rc not seen.
- Panelsim: not run (budget). The menu change adds a config row only; no scene covers the config menu.

## Next
- Run `make -s -C firmware check test` and `tools/panelsim/check.py` through `tools/capped.sh` on main 922d7cd1+ and fork cef72719; then merge.
