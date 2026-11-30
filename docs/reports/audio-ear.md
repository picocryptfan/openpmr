# audio-ear: our volume, gains and NR set from the owner's listening session

Job: `docs/briefs/audio-ear.md`. Branch `audio-ear` in both repositories: here `7a22913` (code), fork `b720be2c` (base `a35008c6`). No device calls. Written 30 Nov 2026 UTC.

## 1. Volume (done)

`firmware/codec/spkvol.[ch]` maps the one volume setting (0-30, config id unchanged) to register 2 (speaker), register 3 (handset) and a sample gain on the speaker channel. Step 30 is the stock's loudest clean setting: register 2 at +6 dB with UHSDR's SVOL 30 sample gain (6.65, +16.5 dB), and register 3 at -10 dB (HVOL 64). Lower steps bring both outputs down by the same dB: 1 dB steps from -50 to -40 dB, 2 dB to -6 dB, then 3 dB. Step 1 is 50 dB under the top; HVOL 50 is 14 dB under it (step 24). Step 0 mutes both.
Fork: `Codec_VolumeSpkrStep` writes both registers; `Codec_VolumeLineOut` takes register 3 from the same step (TX mute rules unchanged, `lineout_gain` no longer used on this board); the sample gain in `audio_driver.c` now runs on PMR171 too (it was mcHF-only, so SVOL above 16 added nothing). `Pmr171Expander_SpeakerAmp` sets expander 0 bit 3 (the stock's speaker amp mode 1) at the first volume update after start-up and never clears it: the owner heard silence where the stock picks mode 2 (HVOL 66-80). Our image never drove the bit before, so it sat clear, the silent state.
Tests: `test_spkvol` (new, 0 failures): mute at 0; amp mode 1 for all 256 inputs; registers never past +6 dB or HVOL 64; monotonic on both outputs; steps finer at the quiet end; step 1 below HVOL 50; the top at the stock's level; the default on HVOL 50.

## 2. Defaults for a fresh config (done, `d561a4a1`)

| Stock (owner's best) | Ours | Sure |
|---|---|---|
| AGC III | `agc_wdsp_conf.mode` 2, already the default (labels I=0 ... V=4, OFF=5) | high |
| IFG 25 shown | `agc_wdsp_conf.thresh` 5 (was 20; the panel shows threshold + 20) | high |
| RFG 54 | `pmr171_rfg` 54 (`PMR171_RFG_DEFAULT`, was the stock's 40) | high |
| AMP A | `pmr171_ab` A, already the default | high |
| HVOL 50 | volume step 24 (was 16, which is now 30 dB under the top); max volume 30 (was 16, which capped the knob) | medium |
| BW 650 Hz-3.2 kHz | SSB starts on UHSDR's 3.2k BPF (centre 1675 Hz), set on a fresh config only | low: what the stock's BW label numbers mean is not traced (`rx-panels.md`, Next) |

No config id added or changed. Volume and AGC threshold defaults are PMR171-only (`CFG_*` in `ui_configuration.c`); mcHF keeps UHSDR's.

## 3. NR (no change needed)

Brief and code differ: `ts.dsp.nr_strength` drives UHSDR's spectral NR (alpha = 0.799 + v/1000), not the LMS (the LMS is the notch), the same as the stock's NR_SD. The stock slider runs 1-200 in steps of 5 (10 at the ends); 6-8 steps under 200 is 165-155, so 7 steps is 160, UHSDR's default already. Medium: the step size at the top is read from code, not watched.

## Warnings

- Which output reaches the speaker is not settled. The owner heard HVOL (register 3) change the speaker's loudness and SVOL above 16 (the sample gain, speaker channel only in UHSDR) too, so this sets both from one step. If only one channel feeds the speaker, the top is still the stock's loudest on that channel.
- The sample gain at the top (6.65) can clip on strong audio, as on the stock at SVOL 30.
- Expander 0 bit 3 is set after start-up and left set at power-off (the stock clears it there).
- A config saved by an earlier image keeps its volume, max volume and threshold; only a fresh config gets the new defaults.

## Checks

On `7a22913` with fork `d561a4a1`: `make -C firmware check test` rc 0, every suite 0 failures, spkvol included. `make -C firmware hamlib` rc 0 (); pytest rc 0 (35 passed in 0.83s). Fork `b720be2c` (first build failed on `FILTER_MASK_SSB`, local to `audio_filter.c`; fixed): `firmware-pmr171 rc=0 105s warnings=37 errors=0`, layout, EEPROM, pins, bool-order and saicheck pass; `firmware-pmr171-rx rc=0  99s warnings=37 errors=0`, 3 of its checks print ok. No new warnings.

## What the owner checks by ear

1. Steps 1-10 on a strong station: quiet enough, each step a small change. 2. Step 24 against the stock's HVOL 50. 3. Step 30 on a weak station: as loud as the stock's SVOL 30, no distortion. 4. Speaker sound at every step (amp mode 1), after TX and back. 5. SSB on the 3.2k BPF against the stock's 650_3.2. 6. NR at 160 at full volume: no far-away echo.

## Next

Spectral NR (roadmap 14): UHSDR's NR is already spectral; what's needed is a judge by ear and by the recorded-noise test against the stock at 160 and 200, then a gain floor or a smoothing change if the echo stays. Then trace the stock's BW labels and which codec output feeds the speaker (SWD read of the expander cache and a register-3-only test).
