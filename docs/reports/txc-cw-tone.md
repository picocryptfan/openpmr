# txc-cw-tone: CW and FM with a sub-tone transmit (10 Dec 2026)
Brief `docs/briefs/txc-cw-tone.md`. Static decode of V3.7.2 (the backup's app) and V3.7.7 (`FW-NEW.bin`) with `tools/stock-ana.sh`, listings in job scratch only, deleted. No device, SWD or key-up. Main `txc-cw-tone` 0ffa5f9a, cd92b334; fork `txc-cw-tone` 1c8e89ae.

## Decoded
- **CW offset `0x080454a8(r0)`** (read by hand, high): `ts+0x1f4` is UHSDR's `ts.cw_offset_mode` and `+0x1f5` its `ts.cw_lsb` (they sit just before `+0x1f8`, `iq_freq_mode`, as in our `uhsdr_board.h`); `+0x120` the sidetone (`ts.cw_sidetone_freq`); `+0x142` the tune flag (`stock-377.md`). Offset 0 unless the mode is 6-8 (the SHIFT modes); then the sidetone, or 750 Hz in tune (`0x080454e8`; UHSDR's tune DDS uses `CW_SIDETONE_FREQ_DEFAULT` 750); in TX (r0 1) + for CW-U, - for CW-L; in RX the opposite sign, UHSDR's `RadioManagement_GetCWDialOffset`. Added to the BK4819's frequency in CW; the Si5351 gets no offset in CW (unchanged).
- **Sub-tone `0x0805f790`** (high): `ts+0x22c` indexes a float table (V3.7.2 `0x080e9fac`, V3.7.7 `0x0811e1a8`, `ts+0x228`): 0 off, then 55 tones 67.0-254.1 Hz, the same as ours's `fm_subaudible_tone_table` index for index (compared by script). On: 0x51 0x9045, 0x07 = low 13 bits of u32(u32(tone) x 20.64888) (`0x0805f4a8`, `0x0805f7c0`); off: 0x51 0. No DCS: 0x51 is written only with 0x9045 or 0. Same rule in V3.7.7 (`0x0805f8e0`, `0x0805f5f8`).
- **FM path edge and wait** (high): V3.7.2 `0x0805f546` FM from the BK4819 above 16 999 999 Hz, 150 µs; V3.7.7 `0x0805f696` from 28 000 000 Hz, 200 µs (`0x0805f6b6`); the HF wait stays 150 µs (`0x0805f678`) in both. (sweep-fix-2, 29 Dec 2026: the wait is microseconds, not ms as first written here: `0x08093c88` counts n x 400 SysTick clocks at 400 MHz.) Six uses of the edge in each version (frequency set, PA word, transmit-on and others, per `stock-377.md`).

## Built
1. CW (main 0ffa5f9a, fork 1c8e89ae): `txc_cw_offset`; BK4819 at dial + TX IF + offset; `TXC_NK_CW` gone. CW needs the exciter's path known (`TXC_NK_IQ`): its carrier sits at baseband +/- the sidetone (`cw_gen.c` `softdds_runIQ`), so its place depends on the mirror; on a mirrored exciter the offset is negated (the model of tx-review-5, inference). Keyer, break-in and TX rules unchanged.
2. Sub-tone: `txc_tone_word`, 0x51 0x9045 and 0x07 in place of 0x51 0; a tone outside 67.0-254.1 Hz still refuses (`TXC_NK_TONE`). **Ours differs from the stock**: the stock cuts the tone to whole Hz before scaling (71.9 Hz sent as 71.0, up to 0.9 Hz low); ours keeps the tenth. Integer tones give the stock's word exactly.
3. FM edge 28 MHz and 200 ms FM wait (V3.7.7); hop's FM edge (`hop.c`) and the refusal text ("FM >28 MHz") moved with it. On the radio: FM from 17 to 28 MHz (17, 15, 12 m, 10 m below 28.0) is no longer refused as FM from 17 MHz; it goes the HF way (Si5351, TX IF, our DSP's FM and tone), so it needs the unit's TX IF and a known exciter path like SSB. Hop sets crossing 28 MHz are refused instead of those crossing 17.
4. Still refused: `TXC_NK_MODE` (DIGI, SAM: mode 6's branch of `0x0804552c`, reads `ts+0xb3`, not decoded); `TXC_NK_FM_PA` (FM from 28 MHz: 0x36 from store +0x2a8 + band and +0x2e0, the unit's values: an SWD read of the running stock or our own per-band table); `TXC_NK_FM_BW` (`0x0805f454(2)`'s 0x43 word: a static decode). Until both FM values are known, FM from 28 MHz never keys, with or without a tone: the tone words are tested on the host only.

## Tests (each mutation of the new code fails, 13 run by script)
test_txcarrier ok (CW offset per mode, both sidebands, tune, mirror, key-ups at 14.2 and 7.03, retune; 55 tone words; tone key-up list; 28 MHz edge; 200 ms), test_txc_glue ok (new: CW inputs, tone from the table), test_hop 77/0, test_txrefuse ok. Not run: the full `make check test`, panelsim (no new fork call).

## Builds
On fork 1c8e89ae, main cd92b334: `both` rc 0 (bootloader 5 warnings, firmware 38, baseline 38); `firmware-pmr171` rc 0, 36 (36), guards ok, bank 1 74 224 B free; `firmware-pmr171-rx` rc 0, 36 (36), guards ok, bank 1 148 116 B free.

## Key-up plan for the coordinator (lowest power, the owner told first)
1. 40 m CW-U 7.030, sidetone 600, CW offset mode 0 (USB TX, the default), key a few dits: read the carrier on a second receiver. Model (inference): dial - 600 Hz; UHSDR itself puts it at dial + 600. Then mode 6 (USB shift): model at the dial. Repeat CW-L (modes 1 and 7): dial + 600, then the dial.
2. 40 m CW, TUNE, mode 8: carrier per step 1 with 750 Hz.
3. 40 m FM 7.240 with 88.5 Hz: HF path, our DSP's tone (not this job's words); read the tone on a CTCSS decoder.
4. 2 m FM 146.52 with 88.5 Hz: expect "TX off: FM >28 MHz not known" and nothing sent (FM_PA, FM_BW). CW on 2 m goes the IF way as SSB does.
Read each time: the refusal reason if any, forward power, SWR, that unkey returns to receive.

## Notes
- The TX range check uses the dial; in CW modes 0-5 the carrier is a sidetone away (model), so at a band edge it could be outside by up to the sidetone. Not changed (TX rules left alone); for review.
- Next: the coordinator's merge check and the key-up plan above.

## txc-cw-tone-2
- Fork f1e9717d: `Pmr171TxPolicy_CheckTx` in CW also checks the dial (XIT included by the caller) plus and minus the sidetone and plus and minus 750 Hz, each through the filter path the dial selects; the first refusal wins and the PA is none. Every key-up path (keys, paddle, CAT, A-CALL, the recheck while keyed, tuner, sweep) comes through it. Other modes unchanged.
- Default chosen: 750 Hz (tune's offset, `TXC_CW_TUNE_HZ`) is checked always, since `ts.tune` is set only after the tune keys; it narrows a CW key-up by up to 750 Hz less the sidetone at a band edge. Row 1 of the key-up plan above settles the side; then one candidate each.
- Main df1de767: `test_txp_glue` `t_cw_carrier` (US, Regional, 20 m): bottom and top edge refused with the dial inside, well inside allowed, the 750 Hz pair, USB unchanged. Taking out the above line fails lines 47 and 51, the below line 45 and 50, the 750 Hz term 50 and 51, the CW gate 53.
- On fork f1e9717d, main df1de767: `both` rc 0 (bootloader 5 warnings, firmware 38, baseline 38); `firmware-pmr171` rc 0, 36 (36), guards ok; `firmware-pmr171-rx` rc 0, 36 (36), guards ok; `test_txp_glue` all passed. No new fork call, no panelsim stub needed. Not run: `make check test`, panelsim (the coordinator's).
