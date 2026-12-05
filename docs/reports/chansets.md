# chansets-1: channel sets in the tester build

Running record; Next at the end.

## Blocks (record index; the list shows index + 1)
- CB 800-839, marine VHF 850-929, 2 m and 70 cm 940-959, MURS 960-969, FRS and GMRS 970-999 (`firmware/chansets/chansets.h`).
- Channels per region (CB, marine, ham, MURS, FRS/GMRS): none 40/66/17/5/30, ITU 1 40/59/9/0/0, ITU 2 40/59/9/5/30, ITU 3 40/59/17/0/0, Canada 40/66/9/0/30, US 40/66/9/5/30.
- No channel is marked receive only (owner, 5 Dec 2026): marine 70, 87B, 88B, WX1-WX7 and the ISS downlink are ordinary channels; TX follows the TX range setting.

## Done
- Tables, loader and host test (69 checks): see commits below.

## Next
- Fork glue: first-start load after the stock import, the menu row "Load Channel Sets"; then the checks.
