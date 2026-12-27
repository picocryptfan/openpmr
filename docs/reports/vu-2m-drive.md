# vu-2m-drive: 2 m by the IF path, its power rule and its modes, still switched off

26 and 27 Dec 2026, branch `vu-2m-drive`, #452. No radio was used and no firmware was built. Nothing keys on 2 m or 70 cm: `PMR171_VU_CONFIRM` is 0 (57), 2 m's row isn't ready (`TXC_VU_2M_READY` 0), 2 m is refused in every mode for its stray signals (76), and no mode but FM is open there or on 70 cm (70).

## 1. The path by band
- `vu_bands` in `firmware/txcarrier/txcarrier.c`, by model and variant A. 2 m is `TXC_VU_IF`: the IF path HF uses, in every mode. 70 cm is `TXC_VU_CHIP`: the BK4819's own FM and nothing else. The key-up, a keyed move, the sub-tone, the power loop and the screens follow the row.
- `test_vu2m`, built with the row ready, keys CW, USB, LSB, AM, DIGI and FM (wide and from the computer too) on 2 m. A CTCSS tone goes out in our own FM; no receiver has checked it.

## 2. The numbers (bench rows 24 to 26)
| factor | 0.0125 | 0.0156 | 0.0195 | 0.0243 | 0.0303 | 0.0378 |
|---|---|---|---|---|---|---|
| watts, FM, 146.520 | 0.002 | 0.049 | 0.318 | 1.16 | 2.93 | 4.94 |

- The curve is these six rows, straight in log watts over log factor. The band's ends give 0.78 and 1.17 times as much (row 25, read at one factor).
- **Start 0.0195:** 0.37 W at the strong end. **Top 0.0330:** by the curve 3.6 W at 146.520, 4.2 W at 148 and 2.8 W at 144. **Least 2 W,** worked out, not read. So 2 m's most is about 3.6 W, not 5: an aim over what the top gives gets the top.
- Why that top: it's the only bound when the detector reads low. It leaves 1.6 dB of watts under the 6 W cap at 148 MHz, about 1.3 dB of drive. How much more a hot PA gives is not known. A row that gives over 4.5 W at its top isn't ready.
- **The numbers hold for the oscillator at its most (gain 7).** If rows 27 to 29 pick a lower gain, the curve must be read again.
- `TXSW_VU_2M_OPEN` stays 0: rows 24 to 26 are FM only, and no other mode has been looked at.

## 3. The drive rule, and the review's six points (@aramder, 26 Dec)
1. **A dead detector** (`b73ccf7d2`). With nothing read the factor climbs to 0.0277 and no further: there a radio 2 dB of drive weaker than this one still reads 0.5 W. 8 results later the drive goes to 0 and the key-up ends (79). In the tests a dead detector stays under 6 W on a radio up to 2.5 dB stronger, and one that reads half up to 1 dB stronger (the top is the bound there). One 0.3 s late settles as usual.
2. **`steep` is gone** (`b73ccf7d2`). A step gives 1 dB of output at most, by the steeper of the curve's slopes at the factor and at the watts read. It's also short enough that a slope of 4.2 dB a dB stays a tenth under the cap. 2.9 W read, 5 W wanted, true slope 1.0 to 4.2: never over 5.7 W.
3. **Strays** (`ab979e2f1`): 2 m is in `txr_spur`. The "10 m and 6 m TX" row doesn't open it; only `TXR_SPUR_2M_SHUT` in the source does.
4. **Sound from the computer:** a bench row, section 6. The row stays not ready until then.
5. **After each step the rule waits 250 ms,** as at the key-up. In that time it never goes up, and comes down only for a reading over 1.5 times the limit. The 6 W cap takes every result as it is. So if the detector does read high after each step, aims over about 3.6 W can end with 79.
6. **Lower aims are scaled by the curve** (`b73ccf7d2`), not by the ratio of the watts.

Also found and mended: TUNE's sound is 1.5 dB louder than FM's, so the old rule could have passed the top by that much. The rule now works in FM's factor and turns it into the mode's at the end.

**The first key-up, with no steady carrier in the last 10 minutes:** SSB, AM, CW and data start from the curve, 10 % of factor under their aim at the strong end. By the curve that is 0.5 W or more anywhere on the band (when 0.75 W or more is asked), and never over the aim. FM starts 3 dB under and climbs. After a key-up that ended at 6 W or with 79, every key-up on the band starts from 0.0195 or less for 10 minutes.

**What it can't see:** in SSB, AM, CW, data and the computer's own I and Q nothing climbs, so a dead detector shows nothing. The curve's start is the bound.

**Mended after the TX review of 27 Dec** (`e5f0fe41b`, `57465e04d`, `7c7926f37`):
- FM with the computer's own I and Q counts as a peak of 1.037 and as held. After a quiet part, full scale at 147.99 MHz stays between 2.5 and 3 W by the curve; the review had read 5.8 W.
- The factor kept for the next key-up is the one that gave the watts kept with it. Before, it was the one in use at the unkey.
- FM keyed on HF and moved to 2 m says 67 again. On 2 m every mode is told 76, never "FM only", also from FT8, JS8, the sweep and the links. AM's map is made again after each reading's write.
- If the power falls back within a key-up because the PA got stronger, and the unkey comes before it settles again, the older, higher factor is kept with its watts. The next start is still under it by its margin.

## 4. SSB and AM: the curve undone (`d91dd9f18`), not called yet
`txc_vue_set` and `txc_vue_apply` put the I/Q's envelope through the inverse of the curve, only on an IF-path row, never over the peak's factor. Third-order products in dB under one tone, two-tone sound, by the curve alone:

| radio's drive against the curve | -2 dB | -1 dB | 0 | +1 dB | +2 dB |
|---|---|---|---|---|---|
| top factor: without / with | 9 / 19 | 10 / 25 | 12 / 95 | 14 / 25 | 16 / 20 |
| factor 0.0240: without / with | 6 / 19 | 7 / 27 | 8 / 100 | 9 / 26 | 10 / 22 |

The 0 column only shows that the inverse is right. A radio 1 dB off gets about 25 dB, so the curve should be moved to the unit first, by the last steady carrier's factor and watts. The phase shift with level is not known. Left to do: that move, the call in `TxProcessor_IqFinalProcessing`, and the I/Q's peak there.

## 5. 70 cm
- Each cause has its own refusal: 80 "TX off: 70 cm needs mic audio", 81 "TX off: 70 cm: narrow FM only". Another mode is 70, now "TX off: FM only on this band": the brief's "70 cm FM only" would be wrong on 2 m while its modes are shut. While `PMR171_VU_CONFIRM` is 0, 57 comes first.
- **5 kHz FM by the BK4819: not known.** Our code writes one deviation word, the stock's (0x40 = 0x34D0, with 0x43 = 0x3028). The stock sends 5 kHz FM by the IF path, so it never asks the chip for it. I found no document in this repository that says what the word's bits do. To settle it: the register's description, then a bench row with a 1 kHz tone, the deviation read at 0x34D0 and at a larger word, and the width of the signal.
- CW by the chip's own carrier: possible, but each edge jumps from nothing to 2.2 W, and nobody has looked at it.

## 6. What the bench must still read
1. Rows 27 to 29, the oscillator's level. Then the curve at the gain chosen, 0.0195 to 0.0378, at 146.520 and both ends, **with the forward count beside the analyzer's watts at every factor from 0.0243 up** (B2 below).
2. Forward after a step: zero span and the counts over one step at about 2 W, for the reading after it (B5 below). High for 250 ms or not?
3. Sound from the computer in FM on 2 m: deviation, and the peak at the ALC.
4. Both bands into a known 3:1: reflected counts a watt (59 refuses both bands until then).
5. Two tones on 146.520 with the curve undone. CW's rise and fall, LSB, data, a CTCSS tone.

## Tests
- On `57465e04d`: the 117 host tests that use a changed file, 117 passed; the screen check (panelsim) 273 of 273 scenes; ARM syntax in the plain, dev and receive-only images, 48 files each, 0 errors. On `f5984f7b4`, their files the same since: web 958 of 958, `test_usbctl.py` 820 of 820.
- The review's mends and its six guards without a test, undone one by one in a copy (21 lines): all 21 fail a test.
- Changed in older tests: 2 m was the example of an allowed frequency in `test_linktxoff_glue` (now 20 m, and 2 m is checked as refused); 80 was the example of a number without words in `test_usbctl.py` (now 90); the texts of 70 and 76.
- 38 new lines undone one by one in a copy, 37 noticed. The other says which result after a step down counts first, and no test tells it apart.
- Not run: a firmware build, the full host suite.

## Open before the switch (the review's B2, B4, B5 and B6)
- **B2, high: 2 m's meter has not been compared with the analyzer from 1 to 6 W.** Its row was fitted from 10.4 to 11.5 W, and the notes of rows 24 to 26 hold no counts. The 2 W least, the aim and the 6 W cap all rest on it. Section 6, line 1 settles it.
- **B4, before any mode but FM opens:** speech and CW are held to the curve, and the 6 W cap reads averages, so a radio 3 dB stronger sends 6.6 W peaks for the whole over. RTTY and PSK skip the limiter: read their peaks first.
- **B5:** if the detector reads high after each step, 2 % of FM key-ups end with 79 on this radio, and 10 to 12 % on one 2 to 3 dB stronger. Section 6, line 2 settles it. **B6, low:** a radio 2 dB weaker can't give 2 W at the low end of the band: 20 % of its key-ups end with 79.
- **After B2 and B5, not built:** a top that follows the frequency by the row's two ends, held at the 4.5 W the rule already allows: about 4.5 W at 146.52 and 3.9 W at 144.01. How far other radios differ is not known: one was measured.

## Open
- The stray refusal is by band, not by model, as it is for 10 m and 6 m.
- The 2 m row in `eepromcal.c`'s V/UHF factor table is no longer used on variant 2.

Next: the merge check. Then rows 27 to 29 and section 6.
