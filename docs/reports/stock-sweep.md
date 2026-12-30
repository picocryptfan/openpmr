# stock-sweep: how the stock firmware runs its SWR sweep

Brief `stock-sweep` (29 Dec 2026, local). Read from the code only: V3.7.2 (the radio's own backup), then compared with V3.7.6 and V3.7.7 routine by routine. No radio, no key-up, no build, no code changed. `ts` = `0x2405d3a0`, `cfg` = `0x24017014`, both V3.7.2. "High" is for the code read, not for a measurement.

## The answers in short
- One key-up, 25 points, about 4.2 to 4.5 s on every band. The next point comes on a timer, not on a new reading.
- At each point the carrier goes off for about 150 **microseconds** while the BK4819 is set up again on the new frequency. The stock never moves the frequency without that step.
- The drive is the band's full factor on power range 1, whatever watts are set: likely 11 to 19 W, not 5 W.
- A high SWR, heat and the TX timer do not end it, as far as the code read shows. Nothing found stops it by hand.

## 1. The order at each point (high)
- The page's tick (`0x08057554`) calls the step `0x080572c8` when the timer gate `0x0806d53c(15, 1)` opens: more than 15 ticks of 10 ms. The step puts the last SWR (`0x24016fe0`) in the point before and sets the dial (`0x24016f94`) to the next point.
- The main loop sees the dial moved (`0x08059ed4`, `0x0805122c`, `0x08051174`) and calls the frequency set `0x08046fd4(0, f, 1)` while keyed. The sweep is in CW, so it goes the way of every mode but FM:
  1. `0x0804537c(1)`: the Si5351's CLK2 again with the same values (the TX IF does not move), no PLL reset, register 3 = 0xFA, 100 µs.
  2. BK4819 0x50 = 0xBB20 (mute), 0x38 and 0x39.
  3. Transmit-on `0x0805f4ec`: 0x36 only when it changed, 0x37 = 0x1D0F, 0x52 = 0x028F, 0x30 = 0, 0x40 = 0, 0x43 = 0x0050, a wait, 0x30 = 0xC0FA.
  4. Expander 0 bit 2 and expander 7 bits 15, 11 and 12 again, same values; the IQ trims; the filters only when the filter's code changes.
- The PA's bias, the TX switch and the relays are not touched between points. There is no unkey.
- **The wait is 150 µs, not 150 ms (high).** `0x08093c88(n)` counts n times a factor on SysTick, and the factor is 400 (`0x0802fd3c`) at a 400 MHz core clock. `0x08093cc8` makes milliseconds by calling it with 1000. V3.7.6 and V3.7.7 work the factor out from the core clock over 1,000,000. `bk4819.md`, `tx-carrier.md`, `txc-cw-tone.md` and our `TXC_WAIT_MS` (150) and `TXC_WAIT_FM_HI_MS` (200) in `firmware/txcarrier/txcarrier.h` took it as ms.

## 2. Time
- 27 steps with 26 gaps of 160 to 170 ms: about 4.2 to 4.5 s, plus the key-up. The count and the gate do not depend on the band, so 40 m and 10 m take the same (counts high; total medium, since slow drawing would add to it).
- 25 readings, at the lower edge and then every 1/25 of the band. The top edge is tuned last and not read.
- A reading is one result of the SWR routine `0x08046638`: 5 samples of forward and of reflected, averaged, worked out on the sixth pass. The sweep takes the last one finished.

## 3. Power
- The helper `0x08057234` steps power range 0 to range 1, sets CW and keys the tune carrier; it puts mode and range back after. The long TUNE press uses the same helper, so the drive is the same as its TUNE (high).
- On board variants 0 to 2 the HF drive is the band's calibration / 100 x 0.55. The watts setting comes in only on variant 2, and only while the tune flag (`ts+0x142`) and the sweep flag (`ts+0x5b0`) are both 0 (`0x08045d0c`). So a sweep runs the band's full factor (high; V3.7.7 the same test). On variant 3 and up the row is picked by the watts setting, so there it counts.
- The same drive in our firmware is step 25, range 1, without our 80 m cap. Another radio at that step (`tools/watts/readings.txt`, set A and D, CW, 12.0 V): 160 m 11.3 W, 80 m 14.4 (capped), 60 m 17.6, 40 m 18.6, 30 m 16.7, 20 m 15.0, 17 m 17.7, 15 m 17.0, 12 m 18.6, 10 m 15.8.
- The stock's own watts in a sweep were never measured (medium). A meter in line, or its forward reading at `0x24016fc8`, would settle it. On power range 0 the stock does not sweep, unless the tune power setting (id 313, default "keep") is set to 0.

## 4. What keeps it safe
- SWR trip: skipped while the tune flag is set (`0x080469b6`). The reading is capped at 14 and the sweep goes on (high). The power loop that could lower the drive is skipped too (`0x080468cc`).
- Heat: over 70 °C the stock sets bit 2 of `ts+0x1ce`. The only reader found outside the routine that sets it is the message `0x080516c4`. No path from it to an unkey was found (medium).
- TX timer (`0x080578f4`): on HF it acts only on power range 0 (`0x0805794c`), and the sweep is on range 1, so it never ends one (high).
- By hand: START does nothing while it runs, the page refuses to close (`0x08058fac`), the PTT routine returns while the tune flag is set, and TUNE does nothing with a page open (high for each; a path not found is possible).
- No watchdog address was found in the image, so a hang while keyed would leave the carrier on (medium).
- START refuses with the dial on V/UHF, and bypasses the tuner first when it is in (`0x08056d80`, high).

## 5. What it draws
- Under 0.05 W forward the SWR routine gives exactly 1.0. The sweep then copies the point before, so a point without power looks like its neighbour. At the first point it copies whatever stands before the array (high).
- The curve is drawn once, when the sweep ends (`ts+0x5be`). The marker (`cfg+0x25c`, point 0 to 24) then goes to the lowest reading (medium: the search routine was read by its call only), and can be moved by hand. Text: frequency to 1 kHz, SWR to one decimal.
- The graph's scale: not known, the drawing library was not read. A photo of the page settles it.

## 6. Bands
- The page takes the band number `ts+0xa9` and its lower edge and width from the region's band table. HF and 6 m can be swept: 160 m 1.8 to 2.0, 60 m 5.332 to 5.405, 30 m 10.1 to 10.15, 20 m 14.0 to 14.35, 17 m 18.068 to 18.168, 15 m 21.0 to 21.45, 12 m 24.89 to 24.99, 10 m 28.0 to 29.7 and 6 m 50 to 54 MHz.
- 80 m ends at 3.8, 3.9 or 4.0 MHz and 40 m at 7.2 or 7.3 MHz by region (high for the tables; which region takes which was not read).
- The V/UHF test looks at the dial, not at the page's band.

## 7. Starting and following it without a person
- No CAT or USB command reaches the page, START or the key poster (`0x08057b28`, high for direct calls). The key poster `0x080596b8` takes a key id and a long mark, and START is key id 0x0A on the page with its third part lit. A USB keyboard on the radio's host port posts the same ids (medium-high).
- To follow a sweep over SWD, read without halting: run flag `0x2401726c` (u8), TX `0x2405d44f` (u8), tune and sweep flags `0x2405d4e2` and `0x2405d950` (u8), dial wanted and set `0x24016f94` and `0x24016f90` (u32, Hz), point `0x24033e10` (u8), next frequency `0x24033e14` (u32), forward W, reflected W and SWR `0x24016fc8`, `0x24016fcc`, `0x24016fe0` (float), power range `0x2405d4c8` (u8), drive factor `0x2405d3e4` (float), the curve `0x240171cc` (25 floats). V3.7.6 and V3.7.7 hold these elsewhere.
- The sweep ends by itself when the next frequency is above the band's top (`0x08057444`). Clearing only the run flag would leave it keyed: the step is then never called again (high).

## V3.7.6 and V3.7.7
The step (V3.7.6 `0x08057b24`, V3.7.7 `0x08057770`), its 15-tick gate, 25 points, the helper, the HF transmit-on and the wait's unit are the same. In both, the FM wait is 200, so 200 µs.

## Docs made out of date
- `docs/stock-firmware.md`, VSWR scan row: corrected in this branch.
- Not changed here: the "150 ms" and "200 ms" in the three reports of section 1 and in `txcarrier.h`; `settings-trace-3.md` section 3 ("no timer found").
- Lead: `protect-trace-3.md` gives the SWR trip about 1.5 s, from one meter pass per 10 ms tick. `0x08059c44` lets up to 8 passes run in one tick, so the trip may be faster. Not settled; timing `0x24016f82` on a radio would do it.

## Next
- Nothing left for this job. For `sweep-fix`: the 0x30 cycle at each move with a wait in microseconds, and its own power, since the stock's is not 5 W.
