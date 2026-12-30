# stock-gaps: what the stock does and ours didn't

Branch `stock-gaps`, from `master` at `d9820dde5`, 30 Dec 2026. All six are in. Host tests only: no firmware build, no full suite, no radio.

## What is in
1. **Receive chain** (`62e3eed91`)
   - The clock chip starts before the receive chip. The front end (expander outputs 0 bit 14 and 2 bits 11 to 13) stays off until the first receive tune.
   - Each receive tune writes the clock chip again first: register 3, 100 us, PLL B, the CLK1 divider and its control byte. By the bus's sums about 2.5 ms.
   - Each unkey sends the whole receive set, moved or not. Expander 7's code (bits 11 and 12) follows the frequency and the mode in receive too. The BK4819's reset waits 10 us, not 10 ms.
   - `test_rxlo` asserted that a plain over sends nothing. It now asserts one more send, since that is the change.
2. **Low voltage cutoff** (`4c897eb69`, `3b21a79d0`): off after 60 s of receive under the level. The stock starts the count again at each key-up, so FT8 on a flat pack was never switched off; since `5462ed7a8` ours adds the receive time up, holds it while keyed or with an update's question up, and starts again only once the supply is back at the level. A key or a knob puts the end off by 10 s while the supply is over 5.5 V. A level or the switch changed while running, with the supply under it already, waits until the supply has been at it once, so a write over a link can't switch the radio off. The links get no warning of their own: the protocol has no message for one. A note shows at 30, 20 and 10 s. The row is off by default; its range (3.0 to 15.6 V) is unchanged, so a level above the supply switches the radio off a minute after the next start. The manual says so. Whether a backup or a stick being written should hold it off too was not checked.
3. **CAT** (`d42dd8a79`)
   - 0x0C 00 sleeps (screen dark, speaker off), 01 wakes; it never powers off. Any key, knob or PTT wakes and does nothing else. Refused while anything sends or waits to. CAT and the app can still key a sleeping radio, and since `d129a806e` a send they ask for (CW text, FT8, a beacon) goes out too and leaves it asleep. A paddle's press that wakes it keys nothing until it is let go. The stock turns the state over whatever the value is; ours follows the value, so that Hamlib's off and on do what they say.
   - 0x33 0 and 1 set USB audio or I/Q, refused in TX; 0x2E reads the setting.
   - 0x1D: 14 is 4 m in region 2, 15 is 2200 m and 16 is 630 m in regions 1 to 3. Ignored in the other regions, whose 14 to 16 are other bands.
4. **The unit's own I/Q trim, id 583** (`248bec2cc`): read at the start, only from an image that passes its check on a model whose levels are traced. Applied at each frequency set, on the I/Q path, through the same limit as the TX IQ rows, so no drive rises. A TX IQ row set by the user replaces it. The debug flag says whether a trim is in use, never its value. That limit costs power: 0.6 dB at a trim of 0.07, 1.8 dB at the largest. It was left so: made up for, one of I and Q would go to 1.07 (1.23 at the largest) times the drive the power step asks for, over the ceiling every other sound keeps to.
5. **Tuner** (`68d192ebc`): the stock's search starts with relays 2 and 3 in (0xC), then tries 0x8. The table's order is unchanged, so stored matches keep their side.

6. **The key-up's wait** (`d835c6953`): 150 us before the carrier, 200 for FM made in the BK4819, as the stock's; it was 150 and 200 ms. The drive still comes on after it, behind the codec, in the stock's order, so every reading taken after the drive keeps its timing.
   - Since `aebab42e1` the drive waits until 10 ms at least have gone by since the T/R pin moved (`TXSW_TR_WAIT_MS`). The stock has 3 to 6 ms there by the bus's sums, not measured. The wait stands at the one place that starts the drive; a build check counts it.
   - CW key memory: it measures how late the air is, so it needs no change. FT8, FT4, JS8 and WSPR work out their silence from the clock once the radio is in transmit, so they start at the same time as before.
   - The rule that a long key-up is no audio clock stall stays, with its test: a relay can still hold the main loop.

## Tests
- On `d835c6953`, the last code commit: 62 host test programs, 0 failed; ARM syntax 186 files, 0 errors (release, dev and rx).
- Each mend undone in a temporary copy: 19 undos, each caught by its test. Two first got through (the cutoff's late look, 0x33's line in the glue); `c99143def` adds the checks.
- The order of the two chips at the start is held by a text check in `test_rxlines`, not by a run of the start itself.

## One look at the radio
1. Receive: the S reading on 7.130 MHz and on one frequency per band, before and after 20 restarts; then a walk through the bands. Expected: the same level each time.
2. Cutoff: a level just above the supply. The notes at 30, 20 and 10 s, then off. A key-up in between holds the count; a key at the end puts it off by 10 s. Someone must be there to press POWER.
3. CAT: `set_powerstat 0`: the screen goes dark, 0x0B is still answered; a key wakes it and does nothing else. 0x33 1 changes the USB row in Settings; 0x1D 16 goes to 630 m in regions 1 to 3.
4. Trim: the debug flag `pmr171_iq_trim_on` reads 1 when the unit holds one. Whether the image falls needs an analyzer: SSB with one tone on a ham band at a low step, the level at the image's side (24 kHz from the carrier's), with and without a TX IQ row set to 0.1. A bench row for Aram's equipment.
5. Tuner: during a TUNE the first set after bypass has relays 2 and 3 in; a stored match still comes back on its band.

6. Key-up, each with the owner's OK: on 40 m at the lowest step, in CW and FM, the time from the key-up to steady forward power, and no trip. With a second receiver or an analyzer: no click and no carrier off frequency at the start. Whether the relays have settled when the drive comes on is not known: do this row before any key-up at more power.

## For the merge
- #470 (`clk-start`), still open, rewrites the clock chip's start. When it merges, the later start tries and the write before each tune (`Pmr171Osc_RxAgain`) need a look together.
- The FM broadcast chip is still not reset at the start: ours leaves it until RADIO opens.
- Needs a transmit review: items 1 (unkey), 3 (PTT while asleep), 4, 5 and 6 touch TX. `docs/briefs/key-up-wait.md` asked for its radio readings before the change; they are row 6 above and still owed.

Next: the review, the merge check, then the radio rows above.
