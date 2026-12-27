# tx-modes: where each mode stands on sending (25 Dec 2026)

Read, not run: no radio, no build, no code changed. Code lines are `batch-12a` at b7e8a5950 (test.15, #427) and, for WSPR, `wspr-send` at d13c69ea6. `G/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `A/` is `uhsdr/mchf-eclipse/drivers/audio/`. "Not on record" means a search of `docs/`, the issue and pull request comments and the own-TX log found nothing; it doesn't prove nobody tried.

## In short
- The Mode setting has 20 modes. 15 send in `batch-12a`; WSPR makes 16 on its own branch. NAVTEX, DSC, Hellschreiber and WeFax only listen.
- Six have been keyed on a real radio in their own mode: USB, CW, AM, FM, FT8 and APRS packets.
- **None has a record of being decoded by another program or station from the radio's own signal.** The bench runs read power and spectrum only.
- test.13 and test.14 can't be used to try the radio's own FT8, FT4, JS8, SSTV, Olivia or packet sends: they go out about 96 dB too weak. `master` has the fix (4d1f333b2).

## Each mode
"Radio": from the radio alone. "App": over the link. "PC": another program, by USB sound and CAT, or KISS.

| Mode | Sends from | Code | Host tests of the send | On a real radio | Read by another program |
|---|---|---|---|---|---|
| USB, LSB voice | radio, app's PTT, PC | `A/tx_processor.c:772` | voicelim, txpeak | USB with one and two steady tones, nine bands, 20 Dec (#15): 11.5 to 19.1 W at step 25. Voice and LSB: not on record | no; the side isn't checked on a receiver |
| AM | the same | `:1083` | ambench | 25 Dec, 20 m and 80 m bench (#427): 4.44 W carrier, 14.3 W peak at step 20, 91 % depth, splatter -40 dBc from 3 kHz out | no |
| FM, narrow and wide | the same | `:850` | fmdev | 160 to 10 m, 16 Dec, outside meter; deviation by bench 25 Dec (#427) | no demodulator used |
| CW | key, paddle, A-CALL, beacon, app, PC | `:1227`, `G/pmr171_cwtext_glue.c:137`, `:331` | cwkeep, cwstop, cwtext, cwtext_glue, beacon | carriers, 90 key-ups on nine bands, 24 Dec (#411). Paddle, keyer and typed text: not on record | no |
| RTTY | A-CALL, USB keyboard, app, PC | `:1174`, `A/rtty.c` | rttytx, cwtext_glue, acall_text | not on record | fldigi read our test tool's RTTY, not the radio's modulator |
| PSK31, 63, 125 | as RTTY | `:1200`, `A/psk.c:730` | pttover, cwtext_glue, acall_text | not on record | as RTTY |
| FT8 | radio (CQ, answer), app, PC | `G/pmr171_ft8_glue.c:240`, `G/pmr171_uimodes_glue.c:354` | ft8, fxrun, send_glue, digsend | 25 Dec, 20 m bench, step 10 (#421): 2.48 W, 13.0 s, ended by itself | WSJT-X read our test generator's FT8 on a computer |
| FT4 | as FT8 | as FT8 | as FT8 | not on record | not on record |
| JS8, all speeds | radio (typed on its keys), app, PC | `G/pmr171_js8_glue.c:484`, `:527` | js8, js8run, js8_compose, digsend | not on record | JS8Call read our test generator's frames on a computer |
| WSPR | radio (branch `wspr-send`), PC | `G/pmr171_wspr_glue.c:271`, `:284` | wspr_tx, send_glue `--wspr` (251 checks) | not on record | `wsprd` read a beacon made by its code, on a computer |
| Olivia, Contestia | app, PC | `G/pmr171_olivia_glue.c:279` | olivia, olivia_glue, digsend | not on record | fldigi's receiver code read our bursts, on a computer |
| SSTV, four modes | app (picture), then PTT; PC | `G/pmr171_dec_glue.c:432` | sstv, send_glue, digsend | not on record | no |
| FreeDV 1600, 700D | radio, app's PTT, PC | `A/tx_processor.c:941`, `A/freedv_uhsdr.c:248` | fdvtail, fdvframe, fdv700 | not on record | no; both ends of our tests use codec2 |
| APRS, packet 1200 | beacon from the radio; app; PC by KISS | `G/pmr171_aprs_glue.c:310`, `:452`, `:468` | aprs_glue, packet, fmdev | 25 Dec, 20 m and 10 m bench (#421, #427): 0.81 W at step 10 | Dire Wolf and multimon-ng read our packets on a computer |
| DIGI | PC's own sound | `A/tx_processor.c:772` | digsend | not on record | no |

Not modes, but on the radio: the voice KEYER can't send. Its recordings come from the receiver and are listen-only (`G/pmr171_keyer_glue.c:223`, `:300`), and nothing calls the one function that loads a clip which may be sent (`:200`). DMR isn't built. Transmitting while hopping is refused (`uhsdr/mchf-eclipse/drivers/ui/radio_management.c:1906`). FT2 and our own ARQ data modes are host code with no sender on the radio.

## Modes that only listen
| Mode | Use on the ham bands | To send it |
|---|---|---|
| Hellschreiber | Yes: a keyboard mode hams use, and fldigi has it | Built since, on branch `hell-send` ([report](hell-send.md)). It was: small. The sender is written and tested on the host (`firmware/hell/hell.c:89` to `:124`). It needs the glue Olivia has, a TEXT_SEND target, a level row in `test_digsend` and the app's send line |
| WeFax | Little: a weather station's own broadcast. SSTV already sends pictures | A picture sender from nothing; one picture takes many minutes keyed |
| NAVTEX | None as NAVTEX: a coast station's own broadcast | An encoder and glue |
| DSC | None: a marine calling signal | An encoder and glue |

Recommended: build Hellschreiber's send; leave the other three listening. The owner decides, since their words cover any of the modes.

## What "reliably" means: every mode passes all eight
1. **Power:** the watts at a set step or figure within 10 % of an outside meter, and right for the mode's duty (FM, RTTY, FT8, JS8, WSPR, SSTV and Olivia are full carrier all the time).
2. **Clean:** harmonics and strays at least 43 dB down; width as the mode's own; for SSB, PSK31 and FreeDV the two-tone products read too.
3. **Decoded** by the program most people use, from the radio's RF, on USB and on LSB where both are offered: WSJT-X, JS8Call, fldigi, Dire Wolf, freedv-gui, an SSTV program. Voice: heard on another receiver, on the right side.
4. **On time** (FT8, FT4, JS8, WSPR): the other program's time offset within its limits.
5. **A long send:** the longest message the mode has, at the highest step we recommend for it, with no trip, no power cut and no fault record.
6. **Ends:** unkeys at its own end, on Stop, PTT, a key, USB pulled and the TX timer, and stays unkeyed.
7. **Every band it's used on**, 160 to 10 m; 6 m, 2 m and 70 cm when those are open.
8. **Ten in a row** with nothing to restart, from each place that can start it (radio, app, PC).

No mode passes today. FT8 has parts of 1, 2 and 6 on one band. FM and CW have 1 on nine bands.

## What stands in the way
- **Two-tone distortion.** Third-order products are 6 to 13 dB under each tone at step 10, 18 to 20 dB at step 25 (#201). An idle PSK31 signal is two tones and FreeDV is many, so expect both to be wide and hard to read. FT8, FT4, JS8, WSPR, RTTY, SSTV and Olivia have a steady envelope and don't suffer from it. The cause is the PA's bias at low drive, not the sound we make. AM is now corrected by a map from the power table; whether the same works for SSB is not known.
- **Long sends.** The longest key-up I found on record is 29 s (40 m, #229). The PA's heat over 110 s isn't measured, and the duty figures are placeholders: 150 s keyed in 300 holds step 10, 240 s refuses the next key-up. By those: FT8 every other slot is 42 % and passes; one WSPR beacon is 37 %, two in back-to-back slots 74 % (my sums), so the second is held at step 10; a long JS8 message in Normal is refused after about 4 min 45 s.
- **The TX timer** is 60 s by default. It cuts Martin M1, Scottie S1 and PD120 pictures (110 to 126 s) and long Olivia texts. `wspr-send` adds 2 to 10 minutes and gives only WSPR a limit of its own; PD120 needs 3.
- **10 m** isn't matched by the station antenna (SWR 14, 25 Dec), so it is a bench job. 10 m and 6 m also send strays at some drive levels (#411).
- **Lowest-step runs prove little:** step 1 reads 0.01 W, too weak for a decode elsewhere.

## The gaps, in order of use (the order is my judgement; no usage figures were found)
| # | Gap | Shortest way to close it |
|---|---|---|
| 1 | FT8 and FT4: never decoded from the radio | Bench: one FT8 and one FT4 at step 10, recorded by a receiver and read by WSJT-X. Then on air: a CQ with the station's call at a few watts; PSK Reporter shows who decoded it |
| 2 | SSB voice: never sent, side not checked | Someone at the radio: 10 s of speech on 40 m LSB and 20 m USB, recorded on another receiver; a two-tone at steps 10, 15 and 20 with the bias change |
| 3 | CW by paddle, keyer and typed text | Typed text needs nobody at the radio: `usbctl.py`'s K4 sends it; fldigi reads it. Paddles need a person |
| 4 | WSPR: needs its TX review and a first beacon | Bench or low power: one 110.6 s beacon, PA temperature read throughout. Then on 40 and 20 m; WSPRnet is the decode. The outside tuner has to be tuned first: 3 to 5 W worked on 24 Dec, about 1 W didn't on 25 Dec |
| 5 | JS8: never keyed | As FT8, read by JS8Call; one message of many frames for the duty rule |
| 6 | APRS, packet: not demodulated | Bench: Dire Wolf on a receiver's sound, narrow and wide |
| 7 | RTTY and PSK31: never keyed, and fldigi hasn't read our modulators | First a host test: `rtty.c` and `psk.c` samples to a file for fldigi. Then the bench row. PSK31 after gap 2's bias work |
| 8 | SSTV, Olivia: never keyed | The timer (above), then the bench row. SSTV also needs an outside decoder on the host first |
| 9 | FreeDV: never keyed | freedv-gui on a file from our sender, then the bench row, after gap 2 |
| 10 | Hellschreiber's sender, KEYER's sendable clips | Code, each a job of its own, if wanted |

**One script closes most of it.** `mode-send`, over the USB link: for each of CW, RTTY, PSK31, FT8, FT4, JS8, Olivia, SSTV (Robot 36), packet and WSPR it sets the mode and step, starts the send with the message the link already has (TEXT_SEND, FT8_SEND, JS8_SEND, SSTV_SEND, PACKET), keeps the time, watts, SWR, PA temperature and why it ended, and unkeys on any limit. A second receiver's sound is recorded beside it, and each file goes to the program that reads that mode. WSPR has no link message yet, so it is started on its page. Today `usbctl.py` refuses every one of these but CW text, by design, so the script needs a TX review before it keys. Whether the bench has a receiver whose sound can be recorded is not known: ask. The spectrum analyzer alone can't show a decode.

## Next
Done: this report. Left: the owner's answer on the four listening modes; briefs for `mode-send` and the RTTY and PSK31 host test; the question about a receiver at the bench. Out of date elsewhere: the manual's chapter 5 table "What has been tried" still has FT8 as not tried (keyed on a bench 25 Dec) and AM as not tried (fixed and read the same day).
