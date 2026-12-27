# Report: digi-tx, plain DIGI transmits (25 Dec 2026)

Branch `digi-tx`, from `own-gain` 1b8ffee0d. Tested on a computer only: no radio, no firmware build yet.

## What was wrong
Plain DIGI (DIGU or DIGL with no codec of the radio's own; DIG-U and DIG-L to a program, WSJT-X's `Data/Pkt`) keyed the radio and sent nothing, for two reasons:
1. `TxProcessor_Run` (`tx_processor.c`) had no branch for it, so I and Q were set to 0.
2. TUNE's tone there was 0 Hz (`AudioManagement_SetSidetoneForDemodMode`), which the sideband filter takes out. A branch alone would not have mended TUNE.

| Checked | How | Result |
|---|---|---|
| 1b8ffee0d, `origin/release-15` 421f3dbc7 (test.15) | its own `tx_processor.c`, run in `test_voicelim`'s harness | 0.000 with sound from USB, microphone and both lines, and with TUNE by all five sources, both sides, five compressor settings |
| test.12, test.13, test.14 | read | no branch, tone 0 Hz, as above |
| before test.12 | not checked | DIGI without a codec dates from 2 Dec 2026 (c1a589439) |

- **PTT:** the mic's PTT, CAT, the app and VOX all key it, and all sent nothing. A voice keyer clip can't start in DIGI: `mode_ok()` takes USB, LSB, AM and FM only (corrected, digi-usb). USB I/Q as the source did go out: it has its own branch.
- **Bluetooth:** its PTT keys as CAT's does. Which input its sound comes in by was not traced.
- **The radio's own sends** (FT8, JS8, SSTV, Olivia, WSPR) start only in USB or LSB, so never in DIGI. RTTY, PSK31 and FreeDV have codecs and were not affected.
- **Screen and meters:** nothing refuses the key-up. By reading, the power meter has no forward power to read. From `own-gain` on, TUNE there would end with "TX OFF: NO POWER MEASURED" where the table gives 3 W or more; test.14 and test.15 have no such trip.
- **On a real radio:** not measured. The samples to the converter are 0; what carrier leaks out is not known.

## The mend
| Commit | What |
|---|---|
| c78721857 | plain DIGI takes SSB's branch, on the side `ts.digi_lsb` holds; the fixed gain 2.5 and ALC decay 10 of `tx_own`; no TX EQ, no compressor of ours, the sends' ceiling of 1.037 and not the voice's; TUNE's tone as in SSB, 750 Hz or the two tones |
| f4cf6f544 | the speaker amp is off while keyed, as in USB and LSB; it stays on with RTTY, PSK31 and FreeDV. The stock leaves it on in DIGI; plain DIGI has no sidetone |
| 46566daba | `test_txpeak` cuts the SSB branch by its new line, and has two stubs more |
| b4829aebd | manual 5 and 7, known issue 42, changelog, `docs/rigctld.md` |

- **Level.** A tone from USB, 750 to 2400 Hz, gives 1.037 of CW's drive at 0 and at -6 dBFS, never more: `wattstab_level()` for DIGI, 1.037. At -30 dBFS it gives 0.08 to 0.09. At the filter's ends it is less: 0.87 at 300 Hz, 0.93 at 2700 Hz.
- **TUNE.** 1.039, the same bits as in USB and LSB; the guard's `DWIN_L_TUNE` is 1.037 to 1.053. `tx_kind()` and `win_level()` needed no change.
- **Trips.** As in USB: the watt limit in every mode, the no-power trip on TUNE only (`carrier_steady`).
- **The TX audio filter** (standard, soprano, tenor, bass) still applies, as it does to a program's sound in USB.
- **The rest, sample for sample.** 750 runs of 1b8ffee0d and c78721857 compared: USB, LSB, AM, FM, CW, RTTY, PSK31 and FreeDV, five sources, with and without TUNE, five compressor settings, and ten of our own sends on both sides. Only plain DIGI differs, and not with USB I/Q.

## For the owner: the microphone in DIGI
Other radios have a data key-up that mutes the microphone and sends the data input: Hamlib calls it "PTT Data (Mic-muted)", and sends Kenwood radios TX1 for it and TX0 for the microphone. Ours has one setting for every mode, "TX audio from", and it starts on mic. The brief's words are followed as written: USB audio sends the computer's sound and never the microphone, and on mic the microphone goes out, in DIGI too, as it does in USB today.
1. Should plain DIGI send the computer's sound even while "TX audio from" is on mic? Recommended: yes, since that is what a data mode does elsewhere, and a program that keys DIGI could then never send the room. It needs a job of its own (VOX and the USB buffer read the setting too). If nothing is said, it follows the setting. The owner said yes on 25 Dec 2026: `digi-usb.md`.

## Tests
On f4cf6f544, 0 failed in each: digitx 1059 checks, digsend 4263, voicelim 1201, fdvair 56, fdvtail 8953, fmdev 3428, fmdec 738, cwkeep 162208, cwstop 78, txrxswitch 1061, txrxswitch_dev 1887, pwrfloor_glue 1729700, drivewin 2853550, pttover 1939, tuner 428500, usbkbd 475, unknown_board 244997, keygate_glue 28, and wattstab, meters_glue, vox_glue, keyup_ops, fault, ft817mode.
On 46566daba, whose firmware code is the same: txpeak 540, ambench 1400 (its cut missed the changed line before), digitx 1059.
ARM syntax check since 1b8ffee0d: plain, dev and rx, on b4829aebd: 3 files each, 0 with errors.

New: `test_digitx` (1059 checks, 4 s). Broken copies in a scratch tree, each caught by a test that ran and failed (exit 1), the copy itself passing: no branch (253 failed), always USB (98), the user's compressor (194), the EQ and compressor on the mic (48), the voice's ceiling (48), no limiter (176), the codecs taken for plain DIGI (3), TUNE at 0 Hz (73), SSB's tune tone in FreeDV (1), the speaker amp left on (1, `test_txrxswitch`).

## Next
The two images, queued (`fwrx digi-tx`), then the review. On a radio: DIG-U with a tone from USB and TUNE at a low step, against USB at the same step.
