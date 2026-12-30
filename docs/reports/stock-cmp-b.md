# stock-cmp-b: the stock's receive code against ours

Brief `stock-cmp`, area B, 29 Dec 2026. Read only: no radio, no build, no code changed. The stock is V3.7.2 (the radio's own backup), read routine by routine with `tools/stock-ana.sh`; ours is master `5e19fc539`. `ts` = `0x2405d3a0`, `store` = `0x24017014`. `0x08093c88(n)` waits n microseconds, `0x080203b4(n)` and `0x08093cc8(n)` n milliseconds.

## The deaf receiver (known issue 26): nothing in the stock heals it
- **No timer writes a radio chip again.** The main loop's seven states (`0x08059c44`) hold no such call. The frequency set `0x08046fd4` runs only when something changed, and at each key-up and unkey.
- **The stock leaves the same registers alone as ours.** Its receive chip driver writes registers 0, 5, 2, 3, 1 and 6 only (`0x0806b7f8`, `0x0806bb44`); 4 and 7 to 15 are never written.
- The stock itself was deaf after a boot test on 30 Nov, and its start does all of mistakes 1 to 3 below. So those three could at best prevent it or shorten it, not cure it. That part is reasoning, not a test.
- What it does more carefully is the start (mistake 1) and the repeats (2 and 3). They are cheap, and they are the only leads this reading gave.

## Mistakes, most harmful first
1. **We start the receive chain in the opposite order (high for the code; the effect not known).** The stock: expanders with the front end off (expander 0 bit 14 low, expander 2 bits 11-13 at 0 0 1, `0x0805ed04`), clock chip (`0x0806d292`, again at `0x08054960`), receive chip (`0x080549e6`), FM chip and BK4819 (`0x0806d8a0`), and the front end on only at the main loop's first 1 s step (`0x08059d6c` to `0x0806d5b0`, once). Ours: front end on with the first expander write (`expander.c:17`, `:26`), then the receive chip's 14 start words, 10 ms apart (`uhsdr_board.c:296`), and the clock chip only after them (`uhsdr_board.c:319`).
   - User: nothing known. From a cold start the receive chip gets its first words before the 22 MHz output runs, if that is its reference (not known). Mend: `Pmr171Osc_Init` before `Pmr171Pll_Init`, and those four expander bits at their off level until the first tune is done. Small; needs a start on the radio.
2. **The clock chip isn't written again on a receive tune (high for the code).** On every receive tune the stock sends register 3 = 0xFC, waits 100 us, then sends PLL B, the CLK1 divider and CLK1's control byte (`0x0804711a` to `0x0804537c(0)`, `0x08045110`), and only then tunes the receive chip. No PLL reset. Ours writes it at start and at each unkey only (`pmr171_osc_glue.c`, "never retuned"). `hardware-reference.md` has the stock's rule; our code didn't take it over.
   - User: if that chip loses a setting while receiving, the stock is right again at the next dial step, ours only after a transmission or a restart. Mend: the unkey's clock writes at a band change, or at each tune once the bus time is measured (about 20 bytes on the slow bus; a turning knob would feel it).
3. **The receive chip isn't sent again at unkey (high).** The stock's unkey forces the whole receive set (`0x08047436`, first argument 1): clock chip, all six words, BK4819, filters. Ours sends the words only if the oscillator's frequency changed or the dial moved while keyed (`radio_management.c:1290`, `:1301`). In CW, SSB and FM with RIT at 0 the two frequencies are equal, so nothing goes out.
   - User: a word lost while transmitting stays lost until the dial moves. Mend: `ts.last_tuning = 0` and `force_update = true` for the unkey's own call, as the moved-dial case does. A few lines and a test.
4. **The stock's FM code on expander 7 isn't followed in receive (high for the code; the effect not known).** Bits 11-12 are written at every pass of the frequency set, a mode change included (`0x080473ac`): both high in FM from 17 MHz up, else one. Ours writes them at key-up and unkey only (`txcarrier.c:999`, `:1019`), so after a change to FM receive has the other code until the first transmission. No receive effect is known. Mend: the same write after a receive tune or a mode change.
5. **A wait in the wrong unit again: the BK4819's reset is held 10 us, not 10 ms (high, harmless).** `0x0805f70e` calls the microsecond wait; `bk4819.c:110` and `docs/reports/bk4819.md` line 9 say 10 ms. It costs 10 ms once, at the first tune. I checked the other waits of this area and found no other wrong unit.
6. **Text that is wrong or can be closed (high).**
   - `freqcal.md` leaves open whether the stock applies "Freq. Calibrate" (id 75). It doesn't: the clock driver's routine for it is empty (`0x08044b7c`), and the copy the BK4819 code makes (`0x24000b58`) has no reader that I found. Hiding our row was right.
   - `spi4-pll.md` leaves open who writes the receive chip's bandwidth byte (`0x2405d22b`): only its start, with 0. So R0 bits 14-16 stay 0, as ours.
   - The `pmr171_osc_glue.c` header reads as if the stock sets the chip only at start; see 2.

## What to learn from the stock
- **Its squelch outside FM (EX_SQL, `0x08031ee8`), for 1.1.** Every 200 blocks: reading = 98 - |dBm| (dBm held to 100) - (RFG - 40) / 5 when RFG is 40 or more, from the smoothed S-meter. At setting s it opens at s + 3 and closes under s - 3 (under s for 1 to 3); 0 is always open. So the default 12 opens at -83 dBm and closes under -89, and 1 opens at -94. Our S-meter's constant differs (next line), so 98 must move with it.
- **Our S-meter reads 13 dB, about 2 S units, above the stock's sum for the same input.** The formula is the same (`0x0803efce`: 19.8 x log10 of the sum + dBm calibration - 225 - 3); ours adds 13 with the calibration loaded (`Pmr171RfPath_DbmOffset`). That was chosen from an antenna-off reading (`smeter-fix.md`), not a known signal, and our RFG starts at 54 where the stock's starts at 40, which lifts both. Not compared: the window before the FFT. A -73 dBm carrier settles it; Aram may have a generator.
- The stock resets and loads the broadcast FM chip at every start (`0x0806d8be`). Ours doesn't touch it until RADIO opens, so after a crash with RADIO open the chip runs on through the restart. It shares the bus with the clock chip.
- On variant A above 2 the stock sets a step attenuator from a table for band and power step on each receive tune (`0x08047356`, `0x0805ca98`), and to 0.5 dB at start on every variant (`0x0806d8ba`). Ours never sets it. Tried on this radio (A 2) on 23 Dec: no level moved.

## Table
rm = `drivers/ui/radio_management.c`, ad = `drivers/audio/audio_driver.c`, both under `uhsdr/mchf-eclipse`.

| Item | Ours | Stock | Verdict |
|---|---|---|---|
| Start order; front end on | `uhsdr_board.c:294`, `:319` | `0x0806d250`, `0x080547bc`, `0x0806d5b0` | mistake 1 |
| Clock chip on a receive tune | none | `0x0804537c` | mistake 2 |
| Receive chip at unkey | rm:1290 | `0x08047436` | mistake 3 |
| Expander 7 bits 11-12 in receive | `txcarrier.c:1019` | `0x080473ac` | mistake 4 |
| BK4819 reset wait | `bk4819.c:110` | `0x0805f70e` | mistake 5 |
| Receive chip: register order, 1 and 10 us waits, fixed words | `spipll.c`, `pmr171_pll_glue.c` | `0x0806b7f8`, `0x0806b7ac` | same |
| Gain word, bit by bit; 14 start words 10 ms apart | `spipll_r1` | `0x0806bb44`, `0x0806bba4`, `0x0806bc00` | same |
| RFG range 0-100, 0-48 with B | `pmr171_cat_glue.h` | `0x08056aec`, `0x08057e00` | same |
| RFG at start 54 | same file | 40 | different on purpose (audio-stock) |
| BK4819 start words and receive-on, sent at each tune | `bk4819.c` | `0x0805f700`, `0x0805f5e8` | same |
| Filters by the dial with RIT, never the oscillator | rm:1366 | `0x080472fe`, by the dial it is given | same |
| Order on a tune: filters, then the oscillator | rm:1366, rm:1378 | clock chip, oscillator, BK4819, then filters | not known (no reason or effect found) |
| Low-pass and band-pass edges; coil order, 10 ms a coil | `rfpath.c` | `0x08046dd8`, `0x0806ce0c`, `0x0806cc60` | same |
| Expander 2 bits 3-4, expander 4 codes, A/B bits | `rfp_exp4.c` | `0x0806cfc4`, `0x0806bc70` | same rule (not read number by number) |
| Expander writes go out even when unchanged | `expander.c:404` | `0x0805ec18` | same; row 7 less often (mistake 4) |
| Codec at unkey: registers 4 and 6 | `Codec_SwitchTxRxMode` | `0x080361d4` | same |
| Automatic codec gain: formula, limit 31, half steps, its two timers | rm:3573 | `0x08046a30` | same |
| FM demodulator, de-emphasis, noise squelch, hysteresis 3 | ad:1295 on | `0x080327e8` | same |
| FM squelch at 18 and up opens at 21 | `FM_SQUELCH_OPEN_TOP` | s + 3, above what a real signal gives | different on purpose (squelch-top) |
| CTCSS detector: window 400, 1.75, 0.9 / 0.1, 2 of 5 | ad, `FM_SUBAUDIBLE_*` | `0x08032ab4` | same |
| AGC set-up: every constant and formula | `audio_agc.c:206` on | `0x080312c8` | same |
| Automatic notch step; noise reduction alpha, 2700 Hz limit | ad:1044, ad:1069 | `0x08033728`, `0x08032c4c` | same |
| S-meter constant | `ui_spectrum.c:2504` | `0x0803efce` | different on purpose; see above |
| S units for V/UHF: none of their own, S9 = -73 | `mainview.c:222` | `0x080e8b08` | same |
| Squelch outside FM | none | `0x08031ee8` | different on purpose (planned for 1.1) |
| Broadcast FM: receiver off while open, own sound source | `fmchip` route | `0x080579ac`, `0x08057aa0` | same |
| Broadcast FM chip: reset at every start; register block by chip id | at open, few registers | `0x0806b59c` | different on purpose (broadcast-fm) |
| Mute at a band change | 130 ms | none seen in the frequency set | not known |
| Step attenuator, variant A above 2 | none | `0x0805ca98` | not known |

## Not known, and next
- Not reached: the AGC, noise reduction and noise blanker as they run (only their set-up), AM and SAM's loop, the FFT window, the receive chip's range table and the expander 4 table read again, hopping's fast tune, DMR receive, V3.7.6 and V3.7.7.
- Next: mends 1 to 3 in one job (receive only, a start and a level reading per band on the radio, `floor.py`), 4 and 5 with it. Then the text of 6.
