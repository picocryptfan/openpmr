# rx-dsp: the stock's receive DSP and WFM, set against UHSDR's

Job: `docs/briefs/rx-dsp.md`. Branch `rx-dsp`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small local scripts; fork `pmr171` read only (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build. Written 29 Nov 2026 UTC.

## Main finding

The stock app is UHSDR built for this hardware: its build path string reads "UHSDR-ForQ900", it holds UHSDR's `TransceiverState` (sample rate field first, set to 48000 at start-up), UHSDR's menu with its strings ("AGC WDSP Mode", "DSP NR Strength", "RX NB Setting", "DSP Notch ConvRate") and UHSDR's filter tables. The receive DSP is UHSDR's, with a new screen layer (emWin-style panels) on top. Most of 0.2's receive DSP is therefore config, not code. (High.)

## Findings, with evidence and confidence

1. Filter widths: the stock's width table is UHSDR's `FilterInfo` unchanged: 30 widths, 300 Hz to 10.0 kHz, the same ids and values (table parsed from the image). High.
2. Filter paths: the stock's path table has UHSDR's 87 entries (`FilterPathDescriptor`, 48 bytes each), the same width ids, variant numbers and centre offsets in the same order. Only the names changed: the stock labels each path by its passband edges, for example `<0_4.8k>`, `<500_2.3k>`, `<250_550>`. High.
3. Per mode (mask bits read from the table, UHSDR's order CW=1, SSB=2, AM=4, FM=8, SAM=16): CW and SSB share 32 paths (15 CW paths on the 300 Hz and 500 Hz filters, 17 on the 1.4k to 2.3k filters); SSB alone has 30 more, to `<0_10.0k>`; AM has 21 (1.4k to 10.0k); FM has 3. So SSB is offered past 4.8 kHz in the table; the manual's "up to 4.8 kHz" is the default or advice, not a table limit. High for the table; the BW key's default cycle per mode is unknown.
4. AM paths carry mask 14 (SSB, AM, FM) where UHSDR's carry AM and SAM (20): if the mask bits mean the same, the stock lets SSB and FM pick the AM paths and SAM loses them. Medium (the stock may have renumbered the modes).
5. FM paths: three, on UHSDR's 3.6, 5.0 and 6.0 kHz filters, labelled `<7.2k>`, `<10.0k>`, `<12.0k>`: the stock shows the two-sided width. High.
6. WFM: the mode label routine shows "WFM" when UHSDR's `FLAGS2_FM_MODE_DEVIATION_5KHZ` bit is set and "NFM" when it is clear; the receive path reads the same bit to pick UHSDR's FM audio scale (5000 for 5 kHz deviation, 10000 for 2.5 kHz). So the stock's WFM is UHSDR's FM demodulator (arctan discriminator, same de-emphasis and squelch constants found in the image) at the 48 kHz IQ rate with 5 kHz deviation scaling, on the three FM filters; NFM is the 2.5 kHz setting. Not broadcast FM: no 96, 192 or 384 kHz rate is used by the DSP, `samp_rate` is set only to 48000, and no stereo decoder was found. Same SAI and LO set-up as the other modes. High for the label and scale; medium for "no other rate" (absence of evidence). Which ranges offer it: unknown (the mode list is not band-gated in the code read).
7. AGC: UHSDR's WDSP AGC is in the image with all its menu items (mode, slope, decay, threshold, hang enable, time, threshold, decay). The stock's RF › AGC panel item maps onto it, but which field and which steps it shows is unknown: the panel code builds its list with labels only (RFG, IFG, SQL, AGC, AMP), and its value handlers were not traced. Medium for "it is WDSP AGC", unknown for the steps.
8. Noise tools: the DSP panel holds NR_SD, NB_SD and PEAK_SD sliders and a PEAK switch, and the image holds UHSDR's NR (strength), NB (setting) and LMS notch items and "NR+NOTCH" label. Ranges on the stock panel: unknown; UHSDR's: NR strength 1 to 200, step 5, default 160; NB 0 to 15; notch 64 taps, delay 128, rate 0 to 40, default 10; manual peak and notch from 200 Hz. Medium that the stock keeps UHSDR's ranges.
9. RF and IF gain, squelch: RFG, IFG and SQL are stock panel items; UHSDR's nearest are max RF gain 0 to 30 (default 10), RX codec gain 0 to 9 (default 9), FM squelch 0 to 20 (default 12). Stock ranges and defaults: unknown.

## Stock beside UHSDR (fork `pmr171`)

| Fact | Stock V3.7.6 | Fork | Kind of change |
|---|---|---|---|
| Filter widths | UHSDR's 30, 300 Hz to 10 kHz | same | none |
| Filter paths | UHSDR's 87, edge labels | same paths, UHSDR names | config (labels) |
| AM path mask | SSB+AM+FM (medium) | AM+SAM | config, owner's choice |
| FM filters | 3, shown 7.2k/10k/12k | 3, shown 3.6k/5k/6k | config (label) |
| WFM / NFM | FM at 5 kHz / 2.5 kHz deviation | same flag, as a menu item | config (MODE long press toggles the flag; mode name) |
| Broadcast FM | none | none | code, optional improvement |
| AGC | WDSP AGC, panel steps unknown | WDSP AGC | config once steps are known |
| NR, NB, notch, peak | UHSDR's, panel sliders | UHSDR's | config (panel to settings) |
| RFG, IFG, SQL | panel items, ranges unknown | max RF gain, codec gain, FM squelch | config |

## Changes the fork needs (for the next job, whole)

1. Config: name the FM mode "NFM" or "WFM" from `FLAGS2_FM_MODE_DEVIATION_5KHZ`, and make MODE long press toggle it in FM (as the stock's MODE long press switches NFM/WFM).
2. Config: show FM filter widths two-sided (7.2k, 10k, 12k) and, if wanted, the other paths by passband edges, as the stock does; a label table beside `FilterPathInfo`, no DSP change.
3. Config: keep UHSDR's SSB set to 10 kHz (wider than the stock's advice); set the BW key's default cycle per mode once the stock's defaults are read (unknown now).
4. Config, owner's choice: whether AM paths are also offered in SSB and FM, as the stock's mask suggests; recommend keeping UHSDR's AM+SAM mask, so SAM keeps its filters.
5. Config: map the RF panel (RFG, IFG, AGC, SQL, AMP) and DSP panel (NR, NB, PEAK sliders, PEAK) onto UHSDR's settings, with UHSDR's ranges until the stock's are known.
6. Code, optional and beyond the stock: broadcast WFM (about 200 kHz channel, ±75 kHz deviation, 50 or 75 µs de-emphasis, maybe stereo) needs an IQ rate of 192 kHz or more or a separate path, so a new SAI rate and decimation. Not needed to match the stock.

Defaults chosen: none in code. Dependencies added: none. Permission changes: none.

## Docs

`docs/stock-firmware.md`: § 3 gains a "Receive DSP" note; gap 2 partly answered (AGC and SQL map onto UHSDR's settings; their stock panel steps are still open).

## Checks

`make -C firmware check test` on 440bc67 (docs only after it): exit 0; calib, keys, spipll, eepromcal and tune ok with 0 failures; si5351 skipped (no fork in this worktree), as before.

## Next

Trace the stock's RF and DSP panel value handlers (the panel built at 0x8090db6 and its callbacks) to read the stock's AGC steps, RFG, IFG and SQL ranges, NR, NB and PEAK slider ranges, and the BW key's default path per mode; then the fork job takes the change list above.
