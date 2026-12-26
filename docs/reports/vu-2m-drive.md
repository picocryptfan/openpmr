# vu-2m-drive: 2 m by the IF path, its power rule and its modes, still switched off

26 Dec 2026, branch `vu-2m-drive` from `bd90f3495`. No radio was used and no firmware was built. `PMR171_VU_CONFIRM` stays 0, 2 m's row isn't ready (57), and no mode but FM is open there (70), so nothing keys on 2 m or 70 cm.

## 1. The path by band
- One table says it: `vu_bands` in `firmware/txcarrier/txcarrier.c`, by model and variant A. 2 m is `TXC_VU_IF`: the IF path HF uses, in every mode, FM included. 70 cm is `TXC_VU_CHIP`: the BK4819's own FM and nothing else.
- `txc_fm_hi`, which already decided the path, now asks it. So the key-up, a keyed move, the sub-tone, the power loop and the screens' "FM by the chip" follow the row. The unkey is the same on both paths: carrier down first, then receive.
- New: 70 cm refuses FM from the computer, wide FM and every other mode before anything is written (`TXC_NK_VU`). Before, the key-up began and failed at step 8.

## 2. The drive rule, `txc_vuf_*`
The aim in watts is the one 70 cm has: 1 to 5 W by the step or the watts set, held down by heat and duty, 2 W at least on 2 m, stop at 6 W.

**A steady carrier (FM, and TUNE in any mode) follows the meter.**
- It starts at the row's start factor, or from the last key-up (below). It climbs by a quarter at most, after two results. With power read, the step is also small enough that the row's steepest climb can't pass the aim.
- A result over 1.1 times the aim brings it back down at once. It then halves between the two factors until they are 3 % apart.
- If the lower of those two gives under 2 W, it stays on the upper one. No steady carrier settles under the least: it ends with 79 instead.
- No power read: it climbs to the row's top, no further. There the drive goes to 0 and the key-up ends (79). At 6 W the drive goes to 0 for the rest of the key-up. A reading that isn't a number never climbs.

**SSB, AM, CW and data are held.** The factor is set once, from the last steady carrier, and only ever goes down: when a result reads over the aim, or when the step is held down. A loop on the average would drive speech peaks up, and CW's average depends on the sending. The factor is scaled so that their peaks give FM's carrier watts (0.875 to 1.037, `tx-power-b.md`). The 6 W limit acts on the same results as on HF.

**The remembered factor** is one entry in memory, never stored: frequency, time, factor times peak, watts.
- Used within 500 kHz and 10 minutes. Gone at a restart, or after a key-up that ended at 6 W or with 79. A held key-up that read over its aim leaves its own lower factor.
- FM starts a quarter under it (1.9 dB of drive), a held mode 1.1 times under (0.8 dB). The drive's gain can rise by that much before the start passes the watts it settled at. Past that nothing bounds the start but the row's top; the first result brings it down.
- A lower aim lowers the factor by the ratio of the watts. That is more than enough unless the watts move by less than the factor does.

The I/Q balance needs nothing new: on transmit it never raises the sound over the factor (`vu-join`).

## 3. The modes on 2 m
- One row in `firmware/txswitch/txswitch.c`, `TXSW_VU_2M_OPEN`, empty and marked waiting on the bench. Each mode opens by adding its name.
- `test_vu2m` is the glue's own test built with made-up numbers in 2 m's row. It keys CW, USB, LSB, AM, DIGI and FM, FM wide and from the computer: BK4819 at dial + IF and muted, CLK2 with our translation, the sideband turned as on HF, CW on the dial.
- **A CTCSS tone goes out by this path, by the code:** our FM modulator adds it to the sound (`tx_processor.c`), as in 10 m's narrow FM, and the test shows the BK4819's own tone stays off. No receiver has checked it on 2 m.

## 4. CW on 70 cm by the BK4819's own carrier
**Possible, but not known to be clean.** With the deviation at 0 and the sound muted the chip should send a plain carrier; nobody has looked at one here.
- Clicks: the least level gives 2.2 W at 446 MHz, and there are only eight levels. So each edge is a jump from nothing to 2.2 W, with no smooth 5 ms rise as HF's CW has. Channel 2 and the bias byte did nothing to 70 cm's watts, so neither can shape it.
- Speed: a write is 24 bits on SPI2, which the screen shares, and a write is dropped while the screen has it. The element edges would move by however long that is; not measured.
- It needs three readings: a carrier with the deviation at 0, the rise and fall when register 0x36 or 0x30 is switched, and the width of its clicks.

## 5. What the bench must read, in this order
1. **2 m at 146.520 in FM by the IF path, the factor up from the last one read, a quarter at a time, to 5.5 W** (rows 24 to 26). Watts and forward count at each. Gives the threshold and the steepest climb, dB a dB.
2. **The same at 144.010 and 147.990.** Start: a factor under 0.5 W at all three. Top: one under 6 W at all three, since a dead meter would take the drive there. Steepest: the most of the three; the rule takes 5.5 at most.
3. **Both bands into a known 3:1**, for the reflected counts a watt. Until they are in `meters.c`, 59 refuses both bands, and the least watts (2 and 3 W) are worked out, not read.
4. **Does forward read high for a while after a step over the threshold,** as it does at the key-up? The rule waits 250 ms at the key-up only (`meters.c`). If it does, the rule comes down for nothing and climbs again.
5. The wide sweep at 2 W and 5 W on 2 m: image, oscillator, harmonics.
6. Then the numbers go on the one line `TXC_VU_2M_IF`, and after a TX review the switch goes on in a bench image: FM at steps 1, 13 and 25, cold, again at once, and after 10 minutes, with a CTCSS tone decoded.
7. The modes, one by one: CW (rise and fall), USB with two tones, LSB, AM, data. A threshold cuts the quiet parts of speech, so SSB and AM may be too distorted to open.

## Tests
- On `88cf7e447`, built afresh: the 28 host tests that use a changed file, 0 failed. New: `test_vu2m`, `test_txswitch_2m`, and the factor rule's cases in `test_txcarrier`.
- The rule was run against made-up PAs: 1 W at 19 factors, four thresholds, three slopes above, 30 steps. None reached 6 W, and each that could reach its aim settled and stayed.
- 49 new lines undone one by one in a copy, 49 caught: 40 on `e15524b48`, 9 on `88cf7e447`, one of them after a new test.
- ARM syntax: 167 files, 0 errors, for the plain, dev and receive-only images, on `88cf7e447`.
- One old check changed: the level cases in `test_txc_glue` at 145 MHz moved to 446 MHz, as 2 m has no BK4819 level any more.
- Panelsim: 273 of 273 scenes pass, on `88cf7e447`.
- Not run: a firmware build, the full host suite, the switch glue with the confirm switch on.

## Open
- **Speech, CW or data first, with no steady carrier in the last 10 minutes,** goes out at the start factor: under 0.5 W. A short FM or TUNE carrier sets it. A refusal that says so would need a code of its own.
- CW's sidetone level is worked out from the factor. How it sounds at 2 m's small factors is not known.
- When a mode opens, the words "FM only" change: `txrefuse.c`, `txpolicy.c`, `web/oproto.js`.
- The 2 m row in `eepromcal.c`'s V/UHF factor table is no longer used on variant 2.

Next: the bench's readings 1 to 3, then the two lines' numbers, then a TX review.
