# fdv-mend: FreeDV on the standard's carriers and on the sideband picked (25 Dec 2026)

On a computer only: the radio wasn't used and no firmware was built. Branch `fdv-mend`, from `modem-hosts` (1d34c041f), whose report found the 700D fault.

## In short
- **700D was one carrier (55.6 Hz) too high, on send and receive.** Mended as codec2 itself did (5696525f9).
- **Every FreeDV over went out on the other sideband from the one picked**, 1600 and 700D alike. Mended (167011d20). Receive was right on both sides already.
- With both, this radio and codec2's own FreeDV read each other in 1600 and 700D, on USB and on LSB, with 0 bits wrong on a clean signal, and so do two of these radios.
- **One check of `test_voicelim` now fails, and it's the check that is wrong** (below). Its change is the coordinator's to decide; until then the full host suite fails on it.

## Who reads whom
Bits wrong of about 19,000 to 21,000 (13 s of test frames), `test_fdvair -v` on 167011d20. "Before" is 1d34c041f. The other station is codec2 1.2.0 behind an SSB radio.

| | Before, USB and LSB | Now: clean and 20 Hz off | Now: in noise, USB / LSB |
|---|---|---|---|
| 1600, ours read by codec2 | nothing; all of it with the other station on the opposite sideband | 0 | 8 dB: 0.73 / 0.68 % |
| 1600, codec2 read by ours | 0 clean | 0 | 8 dB: 0.14 / 0.12 % |
| 1600, ours to ours | nothing | 0 (clean only) | not run |
| 700D, ours read by codec2 | nothing; on the opposite sideband 65 and 71 % wrong | 0 | 4 dB: 1.27 / 0.76 % |
| 700D, codec2 read by ours | 48 to 52 % wrong | 0 | 4 dB: 1.27 / 1.51 % |
| 700D, ours to ours | 49 and 50 % wrong | 0 (clean only) | not run |

- A station set to the other sideband reads nothing now, in all eight pairs tried.
- An older radio and one with this build: 700D can't work. 1600 works in one direction as it is (the older one hears the newer); the other way needs the listener on the opposite sideband.
- Noise is in 2500 Hz against the mean power.

## 700D: where the offset came from
- `drivers/freedv/ofdm.c` is byte for byte UHSDR's (its commit b606547f1a, "FreeDV Update to rev 4121", 21 Mar 2019). Neither UHSDR nor we changed the line.
- codec2 first had `floorf`, which gives 18 for the lowest carrier. It went to `roundf`, which gives 19, because 1500 Hz / 55.6 Hz - 8.5 is 18.5. UHSDR's copies with `floorf` (Feb 2019) were right; those of 8 and 21 Mar 2019 were not.
- codec2 put it right a month later: 36c91431, 24 Apr 2019, "fixed carrier index to be compatible with previous release", which adds `- 1`. codec2 1.2.0 still has it (`src/ofdm.c:370`). The mend is that line, on send and receive.
- The sum is plain single-precision arithmetic, and the firmware isn't built with `-ffast-math`, so the radio should round it as the computer does. Not read back on a radio.

## The sideband
- FreeDV swaps I and Q for the side picked, as UHSDR's SSB does. On this radio's exciter (`TXC_IQ_PLAIN`, the only path in the table) SSB, RTTY and PSK then invert the side (`Pmr171TxCarrier_InvertSb`), and FreeDV didn't. `TxProcessor_FreeDV` now does the same, on the PMR-171 build only.
- On LSB the signal is now as freedv-gui on an LSB radio has it: 1500 Hz of sound at the dial minus 1500, the spectrum turned over. On USB, at the dial plus 1500.
- Receive takes its side as SSB does, with the same I and Q signs. Nothing changed there.
- The start side stays USB on every band. FreeDV's own manual says USB everywhere for RADE; for 1600 and 700D no source was checked.
- What this rests on: FreeDV is now on the side SSB is on. Which side SSB goes out on hasn't been checked on a receiver (known issue 6). One receiver hearing one SSB over settles both.

## The test
`test_fdvair` (56 checks, about 25 s) runs the fork's own text: its FreeDV library, the whole of `tx_processor.c`, `freq_shift.c`, and `audio_driver.c`'s FreeDV receive branch and SSB demodulators. codec2's library is the other station. SSB and RTTY tones go through the same model first, on a plain and a mirrored exciter, so FreeDV is held to their side. codec2's own programs agree: 60 s of our 700D test frames in `freedv_rx`, 0 of 87,282 bits wrong; `freedv_tx`'s in ours, 0 of 92,504; 1600, 11 of 95,616 and 0 of 95,488. Failed before the mends: 26 checks; with the sideband alone mended: 14 (all 700D).

## `test_voicelim`: one check fails
- `test_voicelim.c:607`, FreeDV 700D in noise 0.5: the limited signal must hold step for as many frames as the open one, less one. It got 33 of 36. It uses one fixed run of noise, and the carriers moved under it.
- The same check with 20 runs of noise at each of its four levels: on the old carriers it fails 8 of 80, on the new 9 of 80. The run it has (seed 99) passed on the old carriers by luck of the draw.
- The limiter isn't worse: over those 80 runs a limited signal has 5 to 23 % of its bits wrong, a signal turned down to the same peak 10 to 34 %.
- Proposed: the bits compared over the 20 runs together, at every level, and the step count only where there is no noise. Not changed here.

## PSK in noise and off frequency
`tools/modem-hosts/run.sh WORK psk`, run alone, about 36 minutes. Our sender's text, share of the letters right: ours / fldigi as shipped / fldigi with its squelch off. One run a row; SNR in 2500 Hz.

| | 20 Hz off | 100 Hz off | 100 Hz off, tuned | In noise |
|---|---|---|---|---|
| PSK31 | 100 / 5 / 22 | 15 / 1 / 23 | 100 / 100 / 100 | -6 and -8 dB 100 / 100 / 100, -10 dB 98 / 100 / 100, -12 dB 88 / 86 / 93, -14 dB 69 / 12 / 72 |
| PSK63 | 100 / 5 / 22 | 2 / 1 / 23 | 100 / 100 / 100 | -3 and -5 dB 100 / 100 / 100, -7 dB 98 / 99 / 99, -9 dB 88 / 78 / 93, -11 dB 67 / 12 / 68 |
| PSK125 | 100 / 100 / 100 | 20 / 67 / 100 | 100 / 100 / 100 | 0 and -2 dB 100 / 100 / 100, -4 dB 97 / 99 / 99, -6 dB 86 / 56 / 90, -8 dB 64 / 3 / 59 |

- fldigi reads our PSK in noise a little better than our own decoder does down to about -12, -9 and -6 dB, with its squelch off. As shipped, its squelch shuts first.
- 20 Hz off, ours still reads PSK31 and PSK63 and fldigi doesn't. That is about the receiver, not our signal: tuned, it reads all of it.

## Tests, on 167011d20
Passed: `test_fdvair` 56, `test_fdv`, `test_fdv700` 419, `test_fdvframe` 226, `test_fdvtail` 6,039, `test_send_glue_fdv` 4,020, `test_digsend` 1,324, `test_cwkeep` 162,208, `test_cwstop` 78, `test_txpeak` 540, `test_fmdev` 2,118, `test_ambench` 1,398, `test_ft817mode`, `test_pttover` 1,939, `test_vox_glue`, `test_usbkbd` 470, `test_txc_glue`, `test_txcarrier`. Failed: `test_voicelim`, 1 of 1,184. `armsyn.sh since=1d34c041f` for plain, dev and rx: 2 files, 0 errors. The full host suite was not run. No power, drive, keying or permission change; no dependency added.

## Not checked
Any real radio, and any over on the air. freedv-gui itself (its library was used). The text sent beside the speech.

## Next
1. The coordinator: `test_voicelim`'s check, then the firmware build and the merge check.
2. On the radio: one FreeDV over in 700D and 1600 heard by another station's FreeDV, on USB, then LSB.
