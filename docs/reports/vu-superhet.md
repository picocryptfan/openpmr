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
