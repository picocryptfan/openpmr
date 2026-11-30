# t9-text: report

Branch `t9-text`, from master `3828d01`. Host only, no fork, no device.

## Commits

- docs: mic keypad facts in `docs/hardware-reference.md` ("Keys"), this report.

## Mic keypad (from the stock image, `0x0806db50`, `0x0806dc98`)

- Two ladders: input 10 (PC0) column, input 7 (PF8) row; 20 keys as row x 4 + column, two
  side keys when input 10 is under 500; mic codes 1-22, 23 none (high).
- A RAM table set from flash maps mic codes to panel codes; the bit joins the panel scan's
  key maps, so the codes, press and long press are the panel's, no repeat (high).
- Names: phone pad 1-9, `*` 0 `#`, A-D, P1-P4, UP, DWN (likely); A-D BAND, MODE, AF, RF;
  P1-P4 BW, MENU, left, right; `*` code 14 (TUNE), `#` code 11 (NR); digits 19-28 (likely).
- Not traced: the read's caller, how a mic bit is cleared.

## Next

The mic decoder in `firmware/keys` with its test, then `firmware/t9/`.
