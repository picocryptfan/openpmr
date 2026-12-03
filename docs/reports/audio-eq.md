# audio-eq report

Branch `audio-eq` (main repo), from master 5e5d1c5. Host cores in `firmware/audiofx/`, float32, one call per audio block. The fork was read, not changed.

## 1. EQ (`afx_eq.c`, test `test_audiofx`)

- API: `afx_eq_init(eq, AFX_RX|AFX_TX, fs)`, `afx_eq_set_gain(eq, band, dB)` (-20 to +20, clamped; recomputes only that band, only on a change), `afx_eq_process(eq, buf, n)` in place, `afx_eq_mults(eq, n)`, `afx_eq_stages(eq, out)` packs the active bands for `arm_biquad_cascade_df1_f32`.
- Band plan, five RBJ biquads: 0 low shelf and 1 high shelf with UHSDR's own corners and slopes (RX 250 Hz S 0.7 and 3500 Hz S 0.9; TX 300 Hz S 0.7 and 1700 Hz S 0.9), so `bass_gain`, `treble_gain`, `tx_bass_gain`, `tx_treble_gain` and the stock's BAS and TRB keep their meaning; 2 to 4 peaks at 500, 1000 and 2000 Hz, Q 1 (about 1.4 octaves, so octave neighbours join smoothly): body, nasal and presence inside a 300-2700 Hz voice band. Five, not more: a sixth band inside 2.4 kHz of voice adds cost, not control.
- A band at 0 dB is skipped: all at 0 is bit-exact, and costs nothing.
- Tests (256 checks, 0 failed): `test_centre` (every band at -20, -12, -6, 6, 12, 20 dB, a sine at its centre through the core, RX and TX at 48 kHz and RX at 12 kHz: worst error 0.006 dB; a shelf's centre is half its gain, its plateau at DC or Nyquist the full gain, worst 0.005 dB), `test_flat` (bit-exact at 0, and after 8 dB back to 0; within 0.01 dB), `test_settings` (clamps, no recompute on the same value, packing, UHSDR's corners), `test_extremes` (all bands at -20 and at +20, 48 and 12 kHz: poles inside the unit circle, a second of noise then silence: finite, under 1e-6 within a second), `test_cost`.
- Cost: 5 multiplies a sample per active band: a 32-sample block at 48 kHz costs 320 with bass and treble, 800 with all five.

## 2. TX compressor (`afx_comp.c`, test `test_afxcomp`)

- API: `afx_comp_init(c, fs, ref)` (ref is full scale: 1.0, or 32768 in UHSDR's buffers), `afx_comp_set_level(c, 0..10)` (0 off; 1-10 presets: threshold -3 dB a step, 3:1, 5 ms, 150 ms, make-up half the reduction at 0 dBFS, ceiling -1 dBFS), `afx_comp_set(c, cfg)` for a custom row (threshold -50..0 dBFS, ratio 1..20, attack 1..200 ms, release 10..3000 ms, make-up 0..30 dB, ceiling -20..0 dBFS), `afx_comp_process(c, buf, n)`, `afx_comp_mults`.
- Each block's RMS sets a target gain; the gain moves to it sample by sample, the distance decaying by a fixed factor (adding small steps to the gain lost them to float32 rounding and stretched a 1 s release by 8 %, found by the test), then make-up and a hard clip at the ceiling.
- Against UHSDR's ALC: it sits after `TxProcessor_FilterAudio` (band-pass and bass/treble) and before `TxProcessor_VoiceCompressor` (post-filter gain, then the ALC, knee 30000). With ours on, the fork forces `tx_comp_level` 0 (post-filter gain 1.0, the slowest ALC decay) so UHSDR's own compression is off, and our -1 dBFS ceiling (29205) stays under the ALC knee: the ALC then never acts on steady speech and is left as the last-ditch limiter for the IIR's overshoot. The two never regulate the same level.
- Tests (21 checks, 0 failed): `test_times` (a -40 to -6 dBFS step and back, threshold -20, at 5/150 ms 3:1, 2/50 2:1, 20/500 10:1, 1/1000 20:1: worst time error 0.2 %, static curve within 0.020 dB), `test_ceiling` (noise bursts at full scale, 30 dB make-up, 200 ms attack: never past -3 dBFS, reaches it), `test_off` (fresh and after level 0: bit-exact, cost 0; presets; clamps; back on from unity).
- Cost: 4 multiplies a sample plus one `log10f` and one `powf` a block: 128 and two calls for a 32-sample block at 48 kHz.

## Next

Item 3 (passband edges).
