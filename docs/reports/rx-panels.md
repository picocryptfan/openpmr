# rx-panels: the stock's RF, DSP and AF panel values, and what each sets

Job: `docs/briefs/rx-panels.md`. Branch `rx-panels`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small local scripts; fork `pmr171` read only (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build. Written 29 Nov 2026 UTC. Values are the code's limits and its settings-table defaults, not this unit's saved settings.

## Method and main finding

Each panel has a builder (widget handles kept in a RAM block), one redraw routine per item, and a knob routine that steps the item picked by a row index (`tbb`/`tbh`) and calls that redraw. The stock's state struct at `0x2405d3a0` is UHSDR's `TransceiverState` with fields added (`+0x08` volume, `+0x20` codec gain, `+0x1ad` NR strength sit where UHSDR's settings table points); the settings table rows (id, pointer, default, min, max) give the defaults. Most panel items are UHSDR settings with a panel-only range or step; RFG, HVOL and A/B are the stock's own. High unless marked.

## Table

| Control | Stock range, step, default | Shown as | Field | UHSDR range, default | Fork change |
|---|---|---|---|---|---|
| RF › RFG | 0-100 step 2 with A; 0-48 step 1 with B; default 40 (table 0-102, id 70) | ` %2d`, slider | stock `ts+0x1d`, sent to the SPI gain register (`0x0806bba4`, see spi4-pll) | none | new field and driver call; B clips it to 48 |
| RF › IFG | AGC threshold -20 to 60 step 5, clamped; default 20 | value + 20 (0-80) | `agc_wdsp_conf.thresh` | -20 to 120, default 20 (menu 40) | panel range and step, show +20 |
| RF › SQL | 0-20 step 1, clamped; default 12 (id 304) | ` %2ld` | `ts+0x23a` = UHSDR `ts.fm_sql_threshold` (same row) | 0-20, default 12 | none (panel only) |
| RF › AGC | modes 0-5, wraps; default 2 | I, II, III, IV, V, OFF | `agc_wdsp_conf.mode`; sets `switch_mode` = 1, applies (`0x080330a0`) | 0-5, default 2 (very long ... fast, off) | labels I-V/OFF |
| RF › AMP | 0-1, wraps (A=0, B=1); default 0 on reset | A / B | stock `ts+0x1f`, expander 4 pins (exp4-setting) | none | new field (exp4-setting) |
| DSP › NR_SD | 1-200, step 5 (10 at the ends); default 160 (id 161) | slider = value/2 | `ts.dsp.nr_strength`; alpha = 0.799 + v/1000 | 0-200, default 160 | panel step only |
| DSP › NB_SD | 0-15 step 1; default 0 (id 76) | slider = 10 + 6v | `ts.dsp.nb_setting` | 0-15, default 0 | none |
| DSP › PEAK_SD | 200-5000 Hz (10000 when a mode flag, `*(ts+0x110)+0x1c` = 2, is set) step 250; default 750 (id 357) | slider = Hz/50 (Hz/100) | `ts.dsp.peak_frequency`, re-applies the chain (`0x08033728`) | 200-5000, default 750 | panel step 250; the 10 kHz case (medium) |
| DSP row 1 (no slider) | notch 200-5000 Hz step 250; default 800 | none on this panel | `ts.dsp.notch_frequency` | same | panel step |
| DSP › PEAK, highlight | which slider is lit follows `ts.dsp.active & 0x3d` (NR 1, NB 8, peak 0x20); all grey in FM | colour | `ts.dsp.active` (id 160) | UHSDR bits | none |
| AF › SVOL | 0 to max (max `ts+0x09`, 8-30, default 16) step 1; default 16 (id 8) | slider | `ts.rx_gain[RX_AUDIO_SPKR].value`; then speaker amp mode 1 if volume ≤ 4 or HVOL ≤ 65, else 2 (`0x0806d21c`) | 0 to max, default 16 | the amp-mode call (medium) |
| AF › HVOL | 50-80 step 2; default 73 (id 372) | ` %2ld` | stock `ts+0x1e`, applied by `0x080360c4` (target unknown) | none | new field |
| AF › BAS, TRB | -20 to 20 step 2; defaults 2 and 0 (ids 360, 361); TX values (-20 to 6, default 4) shown in TX | ` %2i` | UHSDR's bass and treble gains (`ts+0x1bc`, `+0x1c0`), chain re-applied | same rows | panel step 2; fork field names not checked |
| AF › MIC, CMP | TX: `ts+0x138` (min 2, step 3), `ts+0x140` | | TX, not traced further | | none here |

SVOL has a second path: with `0x2405e1ec[1]` set (a receive mode named in bk4819.md) it steps `0x2403373c+0x63c` and calls `0x0807337a` instead. Medium.

## CAT levels reached (cmd, data byte d; each also redraws its panel item)

0D: volume `ts+0x08` = d. 0E: HVOL = clamp(d + 50, 50, 80). 0F: mic `ts+0x138` = d. 10: `ts+0x140` = d - 1. 11: bass = d - 20. 12: treble = d - 20. 13: RFG = clamp(d, 0, 100), SPI gain. 14: AGC threshold = d - 20. 15: SQL = d. 16: AGC mode = d - 1, `switch_mode` = 1. 17: A/B = d, expander. 1E: NR strength (sets `ts+0x1a9` = 1 first). 1F: NB = clamp(d, 0, 15) (`ts+0x1a9` = 2). 20: peak frequency, limit 200 (`ts+0x1a9` = 3; scale not read). 23: `ts+0x148` = 21 - clamp(d, 1, 20) (`0x08058258`, `rsb` at `0x08058266`); 24: `ts+0x150` and `+0x160` = 31 - clamp(d, 1, 30) (`0x0805829c`, `rsb` at `0x080582aa`) (fields unknown; the 0x2E bytes 15 and 16 report the inverse, see `rx-fixes.md`). 18-1D, 21, 22, 25, 26: other actions, not levels or not read. 28-37: not read (budget). High for the stores, medium for the NR and peak scale.

## Fork change list (for the next job, whole)

1. Config: RF panel IFG on `agc_wdsp_conf.thresh`, -20 to 60 in steps of 5, shown as threshold + 20; UHSDR's menu keeps -20 to 120.
2. Config: AGC panel wraps 0-5 with labels I, II, III, IV, V, OFF; set `switch_mode` and re-apply as UHSDR's menu does.
3. Config: SQL panel on `ts.fm_sql_threshold` 0-20, step 1.
4. New field and driver: RFG (0-100 step 2, default 40), written to the gain register the SPI routine sets (spi4-pll R1); with B selected clip to 48 and step 1.
5. New field: A/B (`exp4-setting`'s item), default A; it changes RFG's range.
6. Config: DSP panel: NR 1-200 in steps of 5, NB 0-15, peak and notch 200-5000 Hz in steps of 250; lit slider from `ts.dsp.active`; panel off in FM.
7. Config: AF panel: SVOL on the speaker volume up to its max; BAS and TRB -20 to 20 in steps of 2 (TX pair while transmitting).
8. New field: HVOL 50-80 step 2, default 73, for the handset output; its hardware target is still unknown.
9. Config: CAT 0D-17 and 1E-20 as in the CAT list above (offsets d + 50, d - 20, d - 1).

## Not done (budget)

The BW key's default path per mode and its cycle, and whether WFM is limited by band: not traced. CAT 28-37 not read.

## Checks

`make -C firmware check test` on be0069a: exit 0; calib, keys, spipll, eepromcal and tune ok with 0 failures; si5351 skipped (no fork in this worktree), as before. Commits: 04c2f2b (report), be0069a (stock-firmware.md: panel rows in § 3, receive DSP note, gap 2), then this report update.

## Next

Trace the BW key: find the writers of UHSDR's per-mode filter path memory in the stock (start from the filter path table users, rx-dsp) and the MODE long-press handler for a band check; then CAT 28-37 in `0x08057b34`'s table; then the fork job takes the list above.
