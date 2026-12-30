# key-up-wait: every key-up waits 150 ms where the stock waits 150 microseconds

After `sweep-fix` (`docs/reports/sweep-fix.md` section 1). Needs an independent transmit review and a radio run with the owner's OK for each key-up.

## What is known
- The stock's transmit-on (V3.7.2 `0x0805f4ec`, V3.7.7 `0x0805f63c`) waits 150 or 200 **microseconds** before 0x30's TX value. `TXC_WAIT_MS` (150) and `TXC_WAIT_FM_HI_MS` (200) in `firmware/txcarrier/txcarrier.h` hold the same figures as milliseconds. A keyed move was put right by `sweep-fix-2`; the key-up was left.
- So each of our key-ups (PTT, CW, TUNE, VOX, a program, FT8 and the other sends) comes up about 0.15 s late, and the main loop stands still for it.

## What to change
1. The key-up's wait in `txc_key`: `TXC_OP_WAIT_US` with 150 and 200, as `txc_retune` has. One constant each for both.
2. Whatever was built around the 0.15 s: `git grep -n 'TXC_WAIT\|0.16 s\|150 ms'`. Known: the CW key memory (`cw_gen.c` about line 130), the audio clock's stall rule (`pmr171_txprotect_glue.c`, `Pmr171TxProtect_Tick`), `test_tune_glue`, the manual's "about 0.16 seconds" (chapter 5), the lead and tail times of the digital sends. Read each before changing it: some may now start too early, others only wait longer than they need to.
3. The sends' start times: FT8, FT4, JS8 and WSPR start their sound at a slot's time. Check whether any of them allows for the 0.15 s.

## What to read on a radio first, before any figure is changed
- What else in the key-up takes time: relays, the PA switch, the TX mute (10 ms), the bias. With the wait gone, does the drive come on before the relays have settled? The order and every other wait stay as they are until this is read.
- The time from the key-up to steady forward power, at 150 ms and at 150 us, on 40 m at the lowest step, in CW and FM.
- With a second receiver or an analyzer: a click or a carrier off frequency at the start.

## Tests
The list in `test_txcarrier` (the wait's kind and value), `test_txc_glue`, `test_tune_glue`, `test_txprotect` (a stall is still caught), the CW key memory's, each send's start. A broken copy for each guard touched.
