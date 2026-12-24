# stock-376-mic-keys: what the mic key read decodes and which panel key each value becomes (static)

Independent static RE of a stock image (UHSDR ForQ900-H7-V6-171, **V3.7.6**), contributed from outside the project. No device run; described in words, no stock listings. Addresses are running addresses of that image (it is written at `0x08020000`); they sit `0x1ab4` above row 33's (hw-static-2, the SWD backup's app), the same spacing for the read, the poll and the init. Read in the code, not checked on a radio; meanings are inferred.

## 1. The read and PC0's 500 compare

The read (`0x0806f604`) takes one 12-bit ADC3 sample of input 7 (PF8) and one of input 10 (PC0) and writes the key byte (`0x24000e8c` here, starting at 23). PC0's compare (`0x0806f650`) picks the decoder:

- PC0 below 500: PF8 alone. Strictly between 600 and 1000 gives 21, strictly between 1400 and 1800 gives 22, anything else 23.
- PC0 at 500 or above: a 5 x 4 grid from two flash tables (`0x080ecea4`). PF8 table, six entries: 300, 1000, 2000, 3000, 4000, 4100. PC0 table, five entries: 1000, 1800, 3000, 4050, 4100. Row = PF8 band (below 300, 300-999, 1000-1999, 2000-2999, 3000-3999), column = PC0 band (500-999, 1000-1799, 1800-2999, 3000-4049); byte = 4 x row + column, 1-20. PF8 at 4000 or above, or PC0 at 4050 or above, gives 23. The 4100 entries cannot be reached by a 12-bit reading.

23 reads as "no key" (both lines high), inferred.

## 2. Which panel key each value becomes

The poll (`0x0806f74c`) looks the byte up in a 24-entry RAM table (`0x24000e5c`, set from `.data`) of (byte, bit) pairs and sets that bit in the same two 32-bit key maps the front-panel scan writes. Byte 23 maps to bit 33, which sets nothing. With the panel code names in `keys.md`:

| mic byte | panel code | | mic byte | panel code |
|---|---|---|---|---|
| 1, 2, 3 | 20, 21, 22 | | 4 | 3 BAND |
| 5, 6, 7 | 23, 24, 25 | | 8 | 15 MODE |
| 9, 10, 11 | 26, 27, 28 | | 12 | 8 AF |
| 13, 14, 15 | 14, 19, 11 | | 16 | 0 RF |
| 17, 18, 19, 20 | 4 BW, 10 MENU, 7 left, 6 right | | 21, 22 | 17 up, 18 down |

Laid out as the grid, that is 1 2 3 BAND / 4 5 6 MODE / 7 8 9 AF / [14] 0 [11] RF / BW MENU left right, with `keys.md`'s guess digit = code - 19. The digits fall in phone-keypad order with codes 14 and 11 where `*` and `#` sit, which fits that guess (layout only, inferred).

Every one of these codes is also a panel key (matrix or direct input), so the matrix pass clears a mic bit on the next scan once the key is let go: a mic key lasts while it is held. The key task (`0x080523cc`) then treats it like that panel key, with the same press and long-press counts and the same handlers in the main screen's key table (`0x080ea550`). Up and down have entries there, with no handlers.

## 3. When it is read

The scan calls the poll only when `ts+0xaf` is 0 (`0x0806f916`; `ts+0xaf` is the TX state in protect-trace-4), so mic keys are ignored in TX (inferred). In this image the read's only caller is the poll; the init (`0x0806f5a4`) sets up the matrix pins and does not call it (checked for calls, literal pointers and movw/movt). The scan itself also runs once from a set-up sequence (`0x080550b2`, start-up inferred), so the read still runs early, through the poll.

## Not known

- Which physical mic button gives which byte, and whether the PF8-only path is a different mic.
- Names for codes 11, 14 and 19, and where up and down are handled.
- The ladder resistor values.
