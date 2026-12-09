# tx-selftest-9dec: HF TX on 40 m, the coordinator's self key-ups (9 Dec 2026)

The owner was away and allowed self-tests without overdriving; FULL once for 1 s on 40 m ("Yes. Carefully."). All keys by CAT, FM unless said, 2 s (FULL 1 s), the watt limit at 5 W and the script's own SWR 2.5 and over-power stops, listen first. Antenna through the ATU (there is no dummy load). Scripts and logs are local (`$CLAUDE_JOB_DIR/tmp/txself/`). No unit calibration, DAC or TX IF value here: drives are given as fractions of FULL's.

## Builds
- 10:55-12:08 UTC: a local test build of `txif` (fork 27e13768, the TX IF taken from a RAM word set by SWD; not committed).
- From 12:09 UTC: `build/flash/txif-import-57df68e6.elf` (the TX IF imported from the unit's store, `docs/reports/txif-import.md`).

## Results
1. TX IF: RF only with the unit's own stored TX IF; none with 45 MHz or 12 or 24 kHz either side (the sweep in `docs/reports/txif-import.md`).
2. FULL, 7.240 MHz, 1 s: 1.2-1.3 W forward, SWR about 1.5.
3. Drive against power, 7.165 MHz: half of FULL's drive (40 m's drive row doubled by SWD at the "5W" level) gave 0.1 W; a quarter (the "5W" level) stayed under the meter's 0.05 W floor, the raw detector 4-9 counts over receive. About 11 dB of output for 6 dB of drive: the chain expands. The stock did the same: 1 W at its 10 W setting, 21 W at full (8 Dec, the owner's meter).
4. PA9 high (written by SWD while keyed, the stock's mic key-up state): no change at the "5W" level (raw rise 6.5 counts against 5.0 without, within the noise). PA9 is not the gap.
5. TX IF moved by 0.75, 1.5, 2.25 and 3 kHz either way (both oscillators move, the RF stays put), half of FULL's drive: 0.1 W at every point, the same as at the nominal IF. The IF filter is flat there: the carrier is not on its skirt.
6. DAC1 both channels keyed: the same as the stock's keyed read on 40 m (`tx-gain`, 8 Dec read).
7. txif-import build: the imported TX IF equals the stock's own read, status 0 (`pmr171_txcal_check` bytes 72-76 by SWD in receive). FM at power step 1 keyed and unkeyed clean (nothing on the meter).
8. Exp 1 bits 8-10 at the mic's code 7 on a CAT key-up (a local test build, `txexp1`, not committed; 12:29 UTC): power step 15 (60 % of FULL's drive) gave 0.3 W, SWR 1.4. The curve from items 2-3 puts 60 % of FULL's drive at about 0.2 W without it: within the meter's 0.1 W steps, nowhere near the 12 dB. Exp 1's code is not the gap.

## Still not known: ours is about 12 dB under the stock at full on 40 m
Same on both, by `tx-gain` (static) and the reads above: the DSP formula, the factor rule, BK4819, Si5351 drive, WM8731, DAC1, expanders 0 and 2 to 7, the IF filter's flat top, PA9, exp 1's mic code (no 12 dB). Left:
- The stock's own factor (`ts+0x44`), TX gain words and DMA I/Q level at its 21 W key-up: never read.
- SSB against FM: the stock's 21 W was SSB with the mic; ours was FM. By the formula at most 2.2 dB.
- How the 21 W was read (the owner's meter, average or peak): not recorded.
Tests that decide, both with the owner at the radio: (a) ours keyed by the mic at full on 40 m, FM then SSB with a whistle, the owner's meter read; (b) a stock sitting (it can share DMR job 4's): the stock keyed by the mic at full on 40 m, with SWD reads of its factor, TX gain words and DMA I/Q level while keyed, against ours at the same drive.

## Found on the way
- Link `STATE_SET` is refused (error 4, listen only) until control is granted at the radio, as designed: the scripts set the power step by CAT 0x28 (step = value / 4 on range 0).
- CAT 0x0A (USB, USB) was echoed but the mode stayed FM (12:12 UTC, txif-import build): why not known; the SSB tone test waits on it.
- 40 m read -76 to -80 dBm on every frequency tried at 11:55-12:00 UTC (band noise, 9 spots over 160 kHz); listen first was set to -78 dBm for these runs.
