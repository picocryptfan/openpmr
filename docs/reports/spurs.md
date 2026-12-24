# spurs: which lines a key-up can make, and the bench's lines against that list (24 Dec 2026)
`tools/spurs.py` works out every line the radio's own clocks can mix to for a dial frequency, so you know before a sweep what a line there would mean. It gives places only: not whether a line is there, nor how strong. No radio was used.

## Use
Frequencies are in MHz; `--rbw` and `--tone` are in Hz. `--plan` prints the plan and the file each value was read from.
- `tools/spurs.py 28.5 --span 8 32` prints the table; `--csv` gives the same rows. `--mode` is cw (default), usb, lsb, fm5 or fm2.5.
- `tools/spurs.py 28.5 --match 14.250,19.010` names the products within one RBW of lines you measured, or the nearest one, and how likely a match is by chance (from the products within 5 MHz either side).
- `tools/spurs.py 28.5 7.1 --sweeps` gives the fewest sweeps, by band, that hold every line from 1 to 1000 MHz. With no dial it takes each ham band's usual one. The widest sweep is 24 MHz, as in the bench's 8 to 32 MHz at 10 kHz RBW. If your analyzer has too few points for that, set `--max-span` to points x RBW.

28.5 MHz CW has 654 lines at order 5, in 33 sweeps of up to 24 MHz (683 MHz in all), or 203 of up to 2 MHz (57 MHz in all). `--order 3` needs 18 of up to 24 MHz.

## The plan
- IF path (CW, USB, LSB, FM 5 kHz, and FM 2.5 kHz below 28 MHz): LO = dial + 49.95 MHz, CLK2 = 4 x (49.95 MHz - 12 kHz) = 199.752 MHz, divided by 4 at the mixer switch, and CLK0 at 26 MHz. A product is m x LO, n x IF, k x CLK2/d (d 1, 2 or 4) and r x 26 MHz, added or subtracted; its order is m + n + k + r.
- Direct path (FM 2.5 kHz from 28 MHz up): the BK4819 on the dial, 26 MHz, and CLK1 at 22 MHz, which our key-up leaves on there. `--path` forces either path.
- Always in the list, marked: harmonics 2 to 7, half and one and a half times the carrier. On the IF path also the image (dial + 99.9 MHz), the carrier leak (dial + 12 kHz) and the I/Q mirror (dial + 24 kHz); on a sideband also the other sideband.
- "Moves" says what a line does when the dial goes up: stays, with (x2: twice as fast) or against.
- The low-pass column compares a line with the edge where the firmware changes filters. The filters' real curves are not known, nor is what filters a V/UHF key-up.

Limits: the IF is the nominal 49.95 MHz. A unit's own differs, and moves every line with the IF or CLK2 in it. Left out: the receive PLL (whether it runs in TX is not known), the BK4819's inner oscillator, the processor's clocks and the power converters.

## The lines found so far
IF path, 10 kHz RBW, order 5. The table is for CW; USB (1 kHz tone) and FM 5 kHz differ by 4 kHz at most.

| Dial | Line | Product up to order 5 | Nearest product | Chance of a match |
|---|---|---|---|---|
| 28.500 | 14.250 | none; it is half the carrier | +102 kHz | 1 % |
| 28.500 | 13.990, 14.490, 14.860 | none | +362, -138, -508 kHz | 1 % each |
| 28.500 | 17.090, 17.140 | none | -238, -288 kHz | 2 % each |
| 28.500 | 19.000, 19.010 | none; 19.000 is two thirds of the carrier | -74, -84 kHz | 4 % each |
| 28.500 | 21.300 | none | +102 kHz | 4 % |
| 28.600 | 14.300 | none; it is half the carrier | -248 kHz | 2 % |
| 28.600 | 16.210, 15.120, 16.110 | none | +442, -1068, +542 kHz | 1 % each |
| 7.100 | the comb, 1.0 to 1.3 | none from 0.8 to 1.6 MHz | 0.738 MHz from 1.3 | 3 % |
| 14.200 | 1.030 | none | -982 kHz | 4 % |

- None matches with the IF moved by up to 20 kHz either way, so a unit's own IF within that doesn't change the answer.
- On the direct path one line sits at the edge of the RBW: 13.990 is 10 kHz from 14.000 MHz (3 x 22 - 2 x 26 MHz, order 5, 2 % by chance). At order 6, 16.110 is 8 kHz from CLK2 + 2 x 26 MHz - 3 x LO (3 % by chance). One such match among 15 lines is weak evidence.
- So the clocks in this plan don't explain these lines. What does is not known. A line at half the carrier that follows the dial fits a stage dividing by two.

Tests: `python3 -I tools/test-spurs.py`; the merge check runs them with the other `tools/test-*.py`.
