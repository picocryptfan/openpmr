# vu-superhet: the stock's IF path on 2 m and 70 cm, and two new bench knobs

26 Dec 2026, branch `vu-superhet` from `vu-bench` at `962075797`. Bench only: never merged as it is. No radio was used for this job.

## Part 1: how the stock keys CW, SSB and AM there
Static, from the stock V3.7.2 app through `tools/stock-ana.sh`. ts = `0x2405d3a0`, store = `0x24017014`. "Read" means read in the code.

**Yes, the stock's IF path has a power control on 2 m: the I/Q factor `ts+0x44`.** Its size for the band is a trim of the unit's own, and the power setting scales it. The BK4819's own FM never passes it, which is why the setting does nothing in narrow FM. How many watts each value gives is not known: nothing has measured it.

| What | The stock on 2 m and 70 cm, outside narrow FM | Confidence |
|---|---|---|
| Which key-ups | every mode but FM, and FM with the 5 kHz deviation flag (`0x08047126`-`0x0804715e`). No mode is refused: the oscillator's TX check it calls (`0x08044b7e`) always says yes | read |
| Si5351 | CLK2 at 4 x (TX IF + the translation), the same on every band (`0x0804539e`-`0x080453d0`) | read |
| BK4819 | at dial + TX IF, sound muted (0x50 0xBB20), so it is the mixer's oscillator (`0x08046d72`, `0x08047136`) | read; the mixer inferred |
| Register 0x36 | 0xFFB8: gain 1 at its most, gain 2 at 0. Not the band's level, not the power setting (`0x0805f2fa`, `0x0805f372`) | read |
| Exp 5/6 source codes | 7 at key-up, 6 then 4 at unkey, by the band alone (`0x0805ccc4`, called at `0x08047604`) | read |
| Exp 7 bits 11-12 | code 1, written as 2 on variant A 2 and 3 (`0x08047230`, `0x0805ef10`); narrow FM has 3 | read |
| Exp 0 bit 2, exp 7 bit 15 | both high (`0x0806cd88`); narrow FM only lowers exp 7 bit 15 | read |
| Exp 2 | bit 3 to 174 MHz, bit 4 above, by frequency alone (`0x0806cfc4`) | read |
| PA9, DAC 1 and DAC 2 | as in FM: neither `0x08045590` nor `0x08045f54` reads the mode or the power setting | read |
| I/Q factor | the band's percentage x a second one that a start sets to 100 (`0x080547ea`) x setting / 20 (range 0) or / 10 (range 1), 0.55 at most (`0x08045b0e`, `0x08045b56`, `0x08045d0c`) | read |

- The percentage is a trim by design. The stock's own setup row edits the BK4819's level in narrow FM, and this percentage in every other mode (`0x080491f0`-`0x080492a0`). It goes from 0 to 250, 100 in a new unit (ids 486 for 2 m, 487 for 70 cm, table row `0x080e860c`).
- The bench unit read 0.0005 to 0.0100 on 2 m and 0.020 to 0.400 on 70 cm (`vuhf-stock-readings.md`). So 2 m's trim there is one fortieth of 70 cm's. Inferred: 2 m needs far less I/Q for its watts, and its useful range is small numbers.
- A stock check needs no new image: FM with the 5 kHz deviation on 2 m, at power settings 1, 5, 10 and 20. That is a steady carrier by this path.

### Ours against it
Paths: T is `firmware/txcarrier/txcarrier.c`, C is `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.c`, E is `pmr171_eepromcal_glue.c` beside it.
- The same: the BK4819's frequency (T:191), sound muted (T:297), 0x36 (T:314), exp 0 and 7 (T:333-334), the exp 7 code (T:196), CLK2 (`firmware/si5351/si5351_plan.c:112`), the source codes, exp 2 and both DACs (`firmware/txswitch/txswitch.c:62`, `:158`, `:466`). All but the last three are what HF uses today.
- Missing: the whole path is refused there. The mode (`txswitch.c:122`), the factor outside FM (E:619), step 8 on a V/UHF path in a normal build (C:369), and in the bench image any key-up by the IF (C:133, C:373).
- Missing: ids 486 and 487 are not imported. Our 2 m factor is one number, the lowest read on the bench unit, at every step (`firmware/eepromcal/eepromcal.c:832`). SSB, CW and AM need the unit's own trims.
- Differs: the I/Q balance. UHSDR draws a straight line through the points at 28.1 and 29.65 MHz and follows it to any frequency (`uhsdr/mchf-eclipse/drivers/audio/audio_management.c:178`). At 146 MHz that is 76 times the difference between the two, at 446 MHz 270 times. With both unset it is 0. With both set it could raise the I/Q several times over the factor. The stock's rule there is not traced. A release needs the balance held at the last point above 30 MHz.
- Range: at 450 MHz, dial + TX IF is at most 650 MHz with the largest IF we take (200 MHz). The BK4819's range and ours end at 660 (`firmware/bk4819/bk4819.c:7`). So it fits, on any unit.

### Register 0x36's high byte
- The public driver sources for this chip call it the PA bias: an output of 0 to 3.2 V, 255 for 3.2 V. Bit 7 turns that output on, and bits 5-3 and 2-0 are the two gains. Sources: `driver/bk4819.c`, `BK4819_SetupPowerAmplifier`, in `egzumer/uv-k5-firmware-custom` (the comment) and in `DualTachyon/uv-k5-firmware` (the same fields). Read on GitHub on 26 Dec 2026. They are community notes, not the maker's datasheet, which was not found here.
- So it is a voltage on a pin for an outside amplifier, not the chip's own output level. **Whether that pin is wired to anything on this board is not known.** Nothing in our hardware notes mentions it. The knob in part 2 settles it: if the watts don't move, it isn't.
- The same comment gives gain 1 at 1 with gain 2 at 0 as -14.9 dBm, and 4 with 2 as +0.13 dBm, at 280 MHz. Those are its figures, on another board.

### Is part 2 safe to build?
Nothing found stops it. What to expect: with the factor at 0 the BK4819 still runs, at its most, at dial + TX IF. How much of that reaches the PA is not known. The stock does the same at every SSB key-up, so it asks nothing new of the parts, but the first look must be at factor 0.

## Part 2: the bench image's two new words (b25c05ab1)
`pmr171_vub_if`, two 32-bit words, each a number and its complement. Taken once, at the start of a key-up; both off at every start, and then the image keys as before.
- **`path`, low byte: 1 keys the microphone's narrow FM by the IF path.** It takes the same key-up as HF's IF path, with the V/UHF source code, expander 2 and DACs of today. The 5 kHz deviation, USB or line sound, TUNE and every other mode are still refused (58, 70).
- **`iq`: the I/Q factor there, in ten-thousandths, the only thing that sets it.** 0 at a start. At most the highest the stock was read at: 0.0100 on 2 m, 0.400 on 70 cm. If the I/Q balance would raise the sound over that, the factor is lowered by as much.
- **`path`, high byte: 0x36's bias byte,** on either path. 0xFF is the stock's, so nothing can go over it. The chip driver's list lets such a word through only while the bench's own write is under way.
- Refused with 42, nothing written: a wrong or half-written word, a factor over the most, a factor with path 0, or path 1 with `pa_level` or `gain` set (they do nothing there; `gain` does since part 4).
- One guard more, for the IF path: neither DAC comes on unless the sound was scaled by this key-up's own word. A factor left over from another band could be far over 2 m's most.
- The key-up's record has two words more: 53 (path, bias, factor as used) and 54 (the highest factor, in millionths).
- Every older guard covers the new path: the bands, the load, the timer, the 30 s, the 6 W cap, the cut from SysTick, and the unkey that tries again.

### Tests, on b25c05ab1
| Test | Result |
|---|---|
| test_vubench, filled RAM, switch off | 861,050, 861,051 and 1,012 checks, 0 failed |
| test_vub_cal, filled RAM | 151 and 156 checks, 0 failed |
| test_vub_txc; test_vub_meters, both forms | passed |
| test_bk4819, bk_glue, txcarrier, txc_glue, txrxswitch, unknown_board, meters, meters_glue, vufactor, vupower | passed |
| `tools/test-vubench-refused.sh`, a made-up image | 21 passed |
| ARM compiler, syntax only, the 19 files the change reaches: plain, dev, receive only, bench, bench dev | 0 errors |

- The words are tried with every bit wrong, and rewritten at every place of a key-up: it goes by the old words or the new ones, whole, or nothing drives. SysTick's cut, each BK4819 write and each Si5351 write failing are tried on the IF path too.
- 44 new lines undone one by one: 43 caught. The one left, which sound source the unkey remembers, changes nothing today, because the IF path sets that flag again itself.
- One old check changed: it wanted 0x7F90 refused in 0x36 with the bench's list open. That is now a lower bias, which this job allows.
- `test_vubench` now runs the real V/UHF factor rule, cut from the calibration glue, instead of a stand-in.

### Not done, not known
- No firmware was built and nothing was keyed. The full host suite was not run. The shared ARM check has no bench switch: a copy with the bench's two flags was used.
- The base lacked 493 commits of `master` when the job began. They are not merged in.
- Not known: the watts any factor gives, how much of the oscillator reaches the PA at factor 0, and whether the bias pin is wired.

## Part 3
Rows 17 to 23 in `vu-bench-rows.md`. The image's commit, sha256 and addresses are left blank there.

Next: a TX review of 962075797 to b25c05ab1, then `tools/build-uhsdr.sh firmware-pmr171-vubench`, then the blanks in the sheet.

## Part 4: the oscillator's level, and what is ahead of the mixer (27 Dec 2026, 175649c08)
**`gain` now works on the IF path.** 0 to 7 sets 0x36's gain bits there, 0xFF leaves the stock's 7. This replaces part 2's rule that `gain` must be at rest. 0x36 is 0xFFB8 with those bits and the bias byte only lowered. 8 to 0xFE, or `pa_level` off rest, refuse with 42 and nothing is written. The byte is taken once, with the two words, at the start of the key-up, and word 52 shows it.

Rows 24 to 26 say the dial less twice the TX IF is 40 dB under the carrier on 2 m and 23.5 dB on 70 cm. By arithmetic it is the oscillator less three times the TX IF. What sets the level ahead of the mixer, besides the factor and `gain` (static; the parts' names are the teardown's, `docs/hardware-reference.md`):

| What | The stock | Can it be lower or other? |
|---|---|---|
| Si5351 CLK2's strength | code 3, the most (`0x080453b2`); ours the same (`firmware/si5351/si5351_plan.c:8`) | 0 to 2 can be written. CLK2 clocks a divider, a logic part, so its strength should not set the exciter's level; not measured |
| The I/Q switch mixer | driven by that divider, no level setting found | no. A switch driven by a square wave gives three times the TX IF too, 9.5 dB under it in theory. How much gets past the IF filter is not known |
| TX IF | the unit's own, ids 73 and 74 | no: 12 kHz either side of it gave no RF on HF (`tx-selftest-9dec.md`). It would move the line, not lower it |
| Exp 0 bit 2, exp 7 bit 15 | both high | they pick the path: narrow FM lowers the second. No level among them |
| Exp 7 bits 11-12 | code 1 | 3 is narrow FM, 0 is DMR, 2 is not used by the stock: a path too |
| 0x36 gain 2 (bits 0-2) | 0 | already the least |

So the firmware's two handles are the factor and `gain`. Whether three times the TX IF comes from the switch mixer or is made in the LT5560 is not known. Row 27 helps: a line made with the oscillator falls with `gain`, faster than the carrier or not. If it doesn't, what is left is a filter.

Tests on 175649c08: test_vubench 912,760 checks (`run-vubench` all three forms), test_vub_cal, test_vub_meters, test_vub_txc, test_bk4819 and test_txc_glue, 0 failed. Each gain with two bias bytes, every refused byte, every `pa_level`, and the gain rewritten at every place of a key-up. 14 forms with the change undone or broken: all caught. ARM syntax, plain and with the bench's flags: 15 files, 0 errors. No firmware built, nothing keyed.
