# Report: own-gain, the radio's own digital sends at one level (25 Dec 2026)

Branch `own-gain`, from `window-guard` 2a8d9fd59. Tested on a computer only: no radio, no firmware build yet.

## The rule
What the radio makes itself and sends through the compressor stage gets the TX compressor's default (2) always: a gain of 2.5 and an ALC decay of 10. The user's setting is neither read nor changed for it. Code: `tx_own` in `uhsdr/mchf-eclipse/drivers/audio/tx_processor.c`, ff1198cdd.

| What | The function that feeds it | Now |
|---|---|---|
| FT8, FT4 | `fx_tx_fill` | the rule |
| JS8, five speeds | `Pmr171Js8_TxFill` | the rule |
| SSTV | `Pmr171Sstv_TxFill` | the rule |
| Olivia and its kin, forms too | `Pmr171Olivia_TxFill` | the rule |
| WSPR beacon | `Pmr171WsprTx_Fill` | the rule (it had it) |
| TUNE | `softdds_runIQ` in `TxProcessor_AudioBufferFill` | the decay only: it never had the gain |
| Keyer clips | `Pmr171Keyer_TxAudio` | voice: as it was |
| APRS and packets, RTTY, PSK31, CW | their own | never go through the compressor |

All but TUNE and the clips come in by `Pmr171Ft8_TxAudio`. Our own compressor never ran on them: it is not on the USB source.

## What it gives
Against CW's drive, USB, the first 3 s of a send, before and now. Watts go by the square: 0.24 to 0.29 of them went out with the compressor OFF.

| | OFF, before: peak, mean | At 2, before | Now, any setting |
|---|---|---|---|
| FT8 | 0.508, 0.496 | 1.037, 1.015 | 1.037, 1.015 |
| SSTV | 0.612, 0.543 | 1.037, 1.002 | 1.037, 1.002 |
| Olivia 32/1000 | 0.563, 0.454 | 1.037, 0.889 | 1.037, 0.889 |

1. **Sample for sample.** `test_digsend`, `alike()`: eleven sends on USB and LSB are the same bits as at compressor 2 before, with it OFF, at 0 to 12, custom at both ends, and our own at 1, 5 and 10. SSTV's and Olivia's swings too. OFF is compared over the whole send (up to 40 s), the rest over 3 s.
2. **Never more than before at 2 to 10.** The same test: neither peak nor mean is over what each of those settings gave. SSTV's and Olivia's mean was up to 1.5 % higher at 10.
3. **The drive.** `test_pwrfloor_glue`, `own_gain()`: steps 1 to 30 and 0.1 to 20 W, both ranges, every band, three supplies: one drive whatever the setting, never over what 2 to 10 gave. 44,160 key-ups, 438 of them held at a window's edge.
4. **The window guard.** `win_level()` was the only place that read the compressor to work out a level. `dwin_tones()` takes no gain now. The watts tables never read it: they take SSB's 1.037, which is now true at every setting.
5. **What carries over.** `carry()`: a send after loud voice, and an app's audio after a send, are the same bits as after silence, since each key-up clears the ALC and the look-ahead. A send that starts and ends inside loud audio in one key-up never passes 1.037, the limiter's ceiling.

TUNE in USB and LSB: 1.038 to 1.040 at every setting. It was 1.037 with the compressor OFF and 1.052 at 12. `DWIN_L_TUNE` stays as wide as it was, so the guard's edge for TUNE doesn't move up.

## Changed expectations, for the reviewer
- `test_digsend`: an app's audio at compressor 2 is what our sends are compared with at every setting (it was at the same setting).
- `test_pwrfloor_glue` and `test_drivewin`: FT8 with the compressor OFF is guarded at steps 8 to 10 on 17 m, as at 2, not 15 to 22.
- `wsprsend.h`: `Pmr171Ft8_TxAudio` answers 1 for a beacon too, not 2.

## Pages
Manual (Transmitting) and changelog changed. Known issues said nothing else than now: its number 35, sends with almost no power, is about test.14 and before.

## Found, not mended: plain DIGI sends nothing
In plain DIGI (DIGI with no codec) an app's audio over USB, and TUNE, come out of `tx_processor.c` as silence: `TxProcessor_Run` has no branch for that mode, and `ts.dvmode` is off there. Run through the audio path on a computer: 0.000 at every compressor setting, where USB gives the app's tone 1.037. `sb-digi.md` had seen the missing branch and not traced it. USB I/Q as the source has its own branch. Not checked on a radio. The guard and the manual's 17 and 12 m line count plain DIGI as a steady carrier. The brief leaves plain DIGI as it is, so it needs a job of its own.

## For the owner: should the compressor act on an app's audio in the digital modes?
Today it does, in USB and LSB: at -6 dBFS a program's sound goes out at full level at 2, and at about half the drive with the compressor OFF, or our own on. At 12 the gain is 13, so by the sums anything over about -23 dBFS goes out at full level, and hum from the computer comes up with it. How Bluetooth audio goes was not traced. Recommended: leave USB and LSB as they are, since the radio can't tell a voice from data there, and give plain DIGI the fixed default when its transmit is mended, since its sound is always data. If nothing is said, it stays as it is.

## Tests
On ff1198cdd (80da50a58 and later change pages only), 0 failed in each: ambench 1400 checks, cplload_glue 5558, cwkeep 162208, digsend 4263, drivewin 2853550, fdv700 419, fdvair 56, fdvtail 8953, fmdev 3428, pwrcap_glue 1000165, pwrfloor_glue 1729699, pwrwords 53, send_glue 4003, with `--wspr` 3062376, send_glue_fdv 4020, send_glue_rx 1010, setstate_glue, txpeak 540, voicelim 1201, wattset, wattstab_bad 62239. ARM syntax check since 2a8d9fd59, plain, dev and rx: 4 files each, 0 with errors. `test_digsend` takes about 75 s on a busy computer; it was 33.

Broken copies, each in a scratch copy, each caught by a test that ran and failed (exit 1); the copy itself passes:
- by `test_digsend`: the gain by the setting (1028 failed), the decay by the setting (543), a gain of 4 (585), TUNE by the setting (46), the user's gain changed (396), the ALC kept from the last key-up (952), the look-ahead kept (644), no ceiling on a send (809), only a beacon told of (885), the level told too low (378);
- by `test_pwrfloor_glue`: the guard by the compressor (2973), the level told too low (3961).

## Next
The two images, queued (`fwrx own-gain`). Then the review, and a job for plain DIGI's transmit.
