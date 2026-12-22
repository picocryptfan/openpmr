# afsk-sens: AFSK 1200 receive sensitivity

Branch `afsk-sens`, code commits `1886b4db` and `981b0a0a`. Status: `1886b4db` heard weaker packets but lost clean frames with 6 dB of twist (`test_packet` 4 failed); `981b0a0a` (afsk-sens-3, at the end) adds three slicers, hears more, and passes.

## What changed (1886b4db)
- `firmware/test/bench_afsk.c` and `make afsk-bench`, outside the suite: 1200 Bd APRS frames at 12 kHz (the radio's packet rate: FM audio at 48 kHz decimated by 4, `DECRX_FS_SSB` in `decrx.h`) through white noise (SNR in 3 kHz) at 20 to 2 dB, flat and with the high tone 6 dB down (de-emphasis) or up (pre-emphasis). The noise is seeded, so two builds compare frame for frame. 400 frames a cell take about 25 s on this PC.
- `firmware/packet/afsk.c`: the FM discriminator is replaced by two tone detectors: each mixes its tone to 0 Hz, low-passes it (2nd order Butterworth at 0.4 x baud) and takes `|I + jQ|`. The slicer gets (high - low) / (high + low). This is the mark and space amplitude detection described in WB2OSZ's "A Better APRS Packet Demodulator, Part 1, 1200 baud" (Dire Wolf's `doc/` folder). No code was copied. The slicer, bit clock and DCD are unchanged. `bit_level` is still 1 on the higher tone, which `dsc.c` relies on.

## Benchmark, 400 frames a cell, 12 kHz (decoded frames)
| | 16 dB | 14 dB | 12 dB | 10 dB | 9 dB | 8 dB | 7 dB | 6 dB | 5 dB |
|---|---|---|---|---|---|---|---|---|---|
| flat, master | 400 | 400 | 400 | 396 | 380 | 276 | 115 | 9 | 1 |
| flat, 1886b4db | 400 | 400 | 399 | 389 | 376 | 328 | 226 | 69 | 6 |
| high -6 dB, master | 390 | 249 | 16 | 0 | 0 | 0 | 0 | 0 | 0 |
| high -6 dB, 1886b4db | 396 | 376 | 224 | 8 | 0 | 0 | 0 | 0 | 0 |
| high +6 dB, master | 389 | 285 | 28 | 0 | 0 | 0 | 0 | 0 | 0 |
| high +6 dB, 1886b4db | 400 | 398 | 320 | 48 | 3 | 0 | 0 | 0 | 0 |

At 20 dB, every cell decodes 400 of 400. Below 5 dB, every cell decodes none. Neither build gave a duplicate or a false frame.
- Flat audio: about 1 dB gained at the 50 % point. Master falls to 50 % between 8 and 7 dB; the new build gets there at about 7 dB.
- Twisted audio: about 2 dB gained.
- Loss: a few frames at 10 to 12 dB flat (396 to 389 at 10 dB).

## Variants tried and left out (120 frames a cell, totals over 13 levels: flat / -6 dB / +6 dB; master 822 / 314 / 344)
- Tone low pass, 4th order: 0.35, 0.4, 0.45, 0.5, 0.6 x baud gave 720, 808, 843, 864, 774 flat. At 0.8 x baud the other tone leaks through and decoding collapses (32 to 212 flat).
- 2nd order at 0.4 x baud (the one kept): 887 / 426 / 470. At 0.6 and 0.8 x baud it scored worse.
- Per-tone AGC (peak and valley tracked per tone, as in the note's earlier design): worse at every setting tried, 372 to 655 flat.
- A post-detection low pass (0.75 or 1.0 x baud): no gain.
- Not tried, for lack of budget: a band-pass prefilter, and several slicers with space gains side by side (the note's "+" decoders). The slicers would need an HDLC decoder per slicer and duplicate removal in `decrx.c`.

## Tests on 1886b4db
- `test_dsc` passed, `test_decrx` ok, `test_aprs_glue` 88/0 failed, `test_aprs_glue_rx` 4/0 failed.
- `test_packet` failed 4 checks: "twist -6 dB clean" decodes 49/50 (1200 Bd, 12 and 48 kHz) and 47/50 and 48/50 (300 Bd). That condition is the low tone 6 dB down. Its units passed, and so did the clean flat, offset and baud-error cells. The 10 minutes of noise, the 1 minute of silence and the random AFSK gave no false frames (no FAIL line).
- A likely cause, not tested: with twist, the moment the ratio crosses 0 moves within the bit, so lone bits of the weaker tone come out short.
- The firmware images were not built (`tools/build-uhsdr.sh`): the call budget ran out after the failing test.

## Cost on the M7 (arm-none-eabi-gcc -Os, cortex-m7, fpv5-d16)
- `afsk.o` text: 1930 bytes on master, 1788 bytes now.
- One `struct afsk_demod`: 160 bytes on master, 116 bytes now.
- `afsk_demod_feed`: 91 f32 instructions on master, 67 now. These are counts of the code, not instructions executed per sample.
- Work per sample, counted from the source: 2 oscillator updates, 4 biquad sections, 2 `sqrtf` and 1 divide. Master did 1 oscillator update, 4 biquad sections, 1 divide, and its post-detection biquad.
- On the host, `test_packet` measures 84.5 TSC cycles a sample at 12 kHz. The same figure for master was not measured.
- The share of the main loop is not measured: #151 (`run.py diag` CPU blocks) is still open.

## Next
1. Fix the clean-twist loss. Either normalise each tone by a slowly tracked peak before the ratio, or centre the threshold on the tracked levels at the crossing, not only when sampling. Then rerun `build/test_packet` (every clean cell must be 50/50) and `make afsk-bench`.
2. Build both images with `tools/build-uhsdr.sh firmware-pmr171` and `tools/build-uhsdr.sh firmware-pmr171-rx`.
3. Then ask Aram to rerun his Dire Wolf comparison on this branch.

## afsk-sens-2 (20 Dec 2026): Next option 1 tried, and it is the wrong fix
No code commit: the branch's code is still `1886b4db`, so the benchmark, cost and tests above stand, and `test_packet` still fails its 4 checks. The images were not built: a build of code that fails its tests shows nothing. Option 2 is already what the code does: `thr` is the tracked levels' centre at every sample, crossings included.
- Tried: each tone's amplitude tracked mid-run (2nd bit of a run, while locked, 1/16 per bit, the pair held within 12 dB), and the ratio taken as (a1/pk1 - a0/pk0) / (a1/pk1 + a0/pk0).
- First form, both amplitudes starting at 1: 9 checks failed, flat clean at 300 Bd too (46/50, 40/50). Cause: the preamble's flags give one tone runs of 7 bits and the other only lone bits, so only one tone learns its level and the pair skews to the 12 dB limit.
- Second form, each amplitude starting from its first reading, cleared on loss of lock: 6 checks failed. Low tone 6 dB down: 1200 Bd 48/50 (12 kHz) and 46/50 (48 kHz), 300 Bd 1/50 and 2/50; high tone 6 dB down at 300 Bd 33/50 and 35/50 (these passed on `1886b4db`).
- Why, worked out on paper, not measured in the code: each detector also passes some of the other tone (at 300 Bd the tones are 200 Hz apart and the low pass is at 120 Hz, a leak L of about 0.35). Unweighted, that leak scales with its tone, so the steady ratio stays symmetric whatever the twist (about +0.48 and -0.47). The weights break that: with the low tone 6 dB down they give about +0.18 and -0.70, and the slicer's learning gate (|v - thr| > 0.3) then hardly learns the high level.
- It did not fix 1200 Bd either, where the leak is small. So "lone bits of the weaker tone come out short" is not shown to be the cause of the 1200 Bd loss, and why only the low tone down fails (high tone down passes) is not known.
- The attempt's diff is kept outside the repository, local only: `~/.cache/tmp/afsk-sens-2/attempt-weights.diff`.

## Next (afsk-sens-3)
1. Find the cause before another fix: for one failing 1200 Bd frame with the low tone 6 dB down, log each bit's sample value, threshold and clock error (a debug build of `test_packet`), and compare with the same frame flat.
2. Fixes to try once the cause is known: undo the twist at the input (a first order tilt whose slope is learned from the two tones' amplitudes, so the detectors see level tones and the leak stays symmetric), or two slicers, flat and tilted, with duplicate removal in `decrx.c`.
3. Then the benchmark against master, the M7 cost and both images, as afsk-sens-2's brief asks.

## afsk-sens-3 (20 Dec 2026): three slicers, and `test_packet` passes
Code commit `981b0a0a`, Aram's suggestion (several slicers, as in Dire Wolf), tried first. The one pair of tone detectors feeds three slicers, each with its own weight on the lower tone (level, +3 dB, -3 dB), tracked levels, bit clock and DCD (`struct afsk_slicer`). `afsk_demod_feed_n` gives each slicer's bit; `hdlc_multi` (`ax25.c`) runs a deframer per slicer and delivers the first good copy, dropping a copy with the same FCS and length that ends within 32 bit times. `decrx`'s APRS path runs all three; `dsc.c` and `afsk_demod_feed` use slicer 0 alone, as before.
- Weights in `test_packet` (lower tone up and down by): 3 dB 0 failed; 4.5 dB 2 failed and 6 dB 2 failed (300 Bd, lower tone 6 dB down: 49/50 at 12 and 48 kHz); 9 dB 3; 12 dB 4. Why 6 dB, which undoes the twist exactly, does worse than 3 dB is not known.

| 400 frames a cell, 12 kHz | 14 dB | 12 dB | 10 dB | 9 dB | 8 dB | 7 dB | 6 dB | total, 20 to 2 dB |
|---|---|---|---|---|---|---|---|---|
| flat: master / #187 / slicers | 400 / 400 / 400 | 400 / 399 / 400 | 396 / 389 / 400 | 380 / 376 / 397 | 276 / 328 / 381 | 115 / 226 / 268 | 9 / 69 / 79 | 2777 / 2993 / 3133 |
| high -6 dB | 249 / 376 / 392 | 16 / 224 / 303 | 0 / 8 / 47 | 0 / 0 / 9 | 0 | 0 | 0 | 1055 / 1404 / 1551 |
| high +6 dB | 285 / 398 / 400 | 28 / 320 / 363 | 0 / 48 / 127 | 0 / 3 / 22 | 0 | 0 | 0 | 1102 / 1569 / 1712 |

- Master's cells are the table above; its totals add 400 at 20 dB and 0 below 5 dB, as that table says. A build with `-DAFSK_SLICERS=1` gave #187's rows cell for cell, so the benchmark is the same. Slicers at 16 dB: 400 in every row. With +-6 dB weights the totals were 2994 / 1417 / 1571, barely above #187. Every run: duplicates 0, false frames 0 (the benchmark counts the copies its callback gets).
- Tests on `981b0a0a`: `test_packet` 0 failed (every clean cell 50/50; new check: 6 copies of 2 frames, 2 delivered, 4 dropped), `test_decrx` ok, `test_dsc` passed, `test_aprs_glue` 88/0 failed, `test_aprs_glue_rx` 4/0 failed. `test_aprs_glue` still drives one slicer and one deframer; it was not changed.
- M7 cost (flags as above): `afsk.o` text 1788 -> 1960 bytes, `ax25.o` 1826 -> 2112. `struct afsk_demod` 116 -> 180 bytes (a slicer is 28); the APRS deframers 344 (`hdlc_rx`) -> 1064 (`hdlc_multi`), so `decrx`'s packet member is 460 -> 1244 bytes. Whether `decrx`'s union grew is not measured here. Work per sample: #187's (2 oscillators, 4 biquad sections, 2 `sqrtf`) plus, per slicer, a multiply, a divide and the slicer: 3 divides. `test_packet` timed 103.1 TSC cycles a sample at 1200 Bd, 12 kHz (84.5 on #187), but three benchmark runs shared the machine then, so the two figures don't compare cleanly.
- FX.25, for the second of #187 and #182 to merge: #182's `struct pk_rx` holds one deframer and the FX.25 receiver, and drops an FX.25 copy its own deframer already passed (`fx25_dups`). With slicers, either each slicer gets its own `pk_rx` (the tag search and RS decode run on that slicer's bits) or FX.25 stays on slicer 0; every delivery, plain or FX.25, of every slicer goes through the one cross-slicer check; and that check's window must cover an FX.25 block (the RS code block, up to 255 bytes, ends after the plain frame inside it), since 32 bit times would let another slicer's FX.25 copy through. `t_fx25`'s clean case must still give one record.
- Images, both on `981b0a0a` through `tools/build-uhsdr.sh`: `firmware-pmr171` rc=0, 0 errors (text 1064787, data 4264, bss 623680); `firmware-pmr171-rx` rc=0, 0 errors (968187, 4148, 615336); each 36 warnings (not read). Not compared with a master build.
- Next: Aram's Dire Wolf comparison on this branch, then a receive test on the radio.
