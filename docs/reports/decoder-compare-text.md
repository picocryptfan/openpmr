# decoder-compare-text: CW, RTTY, PSK31, NAVTEX, Olivia, Hell and WeFax against fldigi (first pass, not complete)

Brief `dec-cmp-text`, 23 Dec 2026. fldigi 4.2.06 (Debian trixie), the unmodified program, fed from files. Ours is `origin/master` 466a91fa9, with the menu's default settings. How it is run, the SNR (2500 Hz; key-down power for CW, mean power for the rest) and the scoring (extra characters count against): `tools/decoder-compare/text/README.md`. "Shipped" is fldigi's squelch on at 30, as it installs; "open" is its squelch off, as a user has it for a weak signal.

Not modelled: the radio's AGC and its own filters. Both sides get white noise cut to 200-3000 Hz.

## Results so far
SNR in dB for 50 % / 90 % of characters right. "nm": not measured yet.

| mode, condition | characters | ours | fldigi shipped | fldigi open | gap at 50 / 90 %, ours to open |
|---|---|---|---|---|---|
| PSK31 steady | 1500 | about -9.7 / -6.2 | -12.7 / -11.3 | -15.1 / -12.4 | 5.4 / 6.2 worse |
| RTTY 45 steady | 750 | -8.5 / -5.1 | -7.0 / -6.1 | -10.5 / -6.8 | 2.0 / 1.7 worse |
| NAVTEX steady | 2000 | -7.1 / -5.0 | -8.0 / -6.6 | -7.8 / -5.8 | 0.7 / 0.8 worse (0.9 / 1.6 to shipped) |

Single points, share right (points at half length: 300 characters of CW, 200 of Olivia):

| mode, condition, SNR | ours | shipped | open |
|---|---|---|---|
| CW 20 WPM, 0 dB | 1.000 | 0.000 (squelch) | 0.983 |
| CW 20 WPM, +30 dB | **0.188** | 0.974 | 0.987 |
| PSK31 fading, -10 dB | 0.358 | 0.449 | 0.724 |
| Olivia 8/250, +30 dB | 1.000 | 0.000 (squelch) | 0.965 |
| Olivia 8/250, -12 dB | 1.000 | 0.000 (0.010 at -10, 0.921 at -8) | 0.960 |

- Hell: ours reads 1.000 at +30, +3, 0 and -2 dB. fldigi's figure is not known: my hook on its picture caught nothing, and the 0.000 in `hell.jsonl` is that fault, not fldigi's.
- WeFax: not measured. Two starts failed on faults in my script; both are fixed, neither fix has been run.
- Not measured for any mode: false characters on 30 minutes of noise; fldigi in the uneven or changing-speed CW, in the neighbour, 20 Hz and clock error conditions; the other Olivia and Contestia pairs; fldigi's CW with its SOM decoder.
- The points read off the half-length pass are good to about 0.5 dB, the full ones to about 0.3 dB, by the brief's yardstick; repeats with other seeds were not run.
- fldigi with its squelch on is not repeatable near the threshold: the same RTTY file gave 174, 178 and 170 bytes. With the squelch off, three runs gave the same bytes. Leaving out its drawing changed no other output.

## What causes the gaps (one change at a time to our source, the same audio on every variant)
- **CW, a bug: a strong signal is blanked.** The crash blanker (`cwrx.c`, `key: blank`) zeroes samples over 8 times the mean level, and the mean does not rise while it blanks, so a signal that comes up after a quiet spell stays blanked. Share right at 5, 10, 15, 20, 25, 30, 40 dB: .985 .987 1.000 .980 **.183 .138 .208**; blanker out: 1.000 1.000 1.000 .992 1.000 1.000 1.000. How far the radio's AGC hides this on the air is not known; a recording would settle it.
- **PSK31, the AFC.** It follows noise. Share right at -16, -14, -12, -10, -8 dB: as it is .029 .141 .268 .451 .694; AFC held .184 .506 .827 .968 .998; AFC held and the squelch on characters out .472 .690 .883 .972 .991; AFC 33 times slower and the squelch at 0.7 .397 .681 .867 .977 .996. The last two match open fldigi's 50 % point. These signals were on frequency: a held or very slow AFC needs a separate way to find a signal up to 50 Hz off, not tried.
- **RTTY, the tone filters.** Two one-pole low passes a tone; a one-bit sliding sum (the matched filter) gives .576 .872 .966 .998 against .530 .810 .939 .980 at -8, -6, -4, -2 dB, about 0.8 dB at 90 %, and .869 .937 against .828 .905 in fading at 0 and 4 dB. The squelch costs about 0.10 at -8 dB. The rest of the gap to fldigi is not traced.
- **NAVTEX, the lock, then hard bits.** Holding the bit phase longer and adding the two copies' soft bits: .903 .858 .405 against .536 .089 .013 at -7, -8, -9 dB, about 1.7 dB at 50 %, which would pass fldigi by about 0.8 dB. Soft bits alone give .747 at -7 dB. fldigi also adds the copies, from its source. In one fading run the change about doubled the share right at -2 dB.
- **CW, uneven sending** (ours only): .81 to .85 at 0 and 10 dB with 20 % uneven timing; .95 to 1.00 with 10 % and 12 to 30 WPM. Narrower filters gain about 2 dB on machine keying near -4 dB (.963 against .721) but lose on 20 % uneven timing (.742 against .810 at 0 dB), so a plain narrowing is not the fix.
- **CW beside a signal 200 Hz away, 30 dB up** (ours only): .07 at 10 dB. A filter one half dit long gives .26. fldigi's figure is needed before calling it a gap.

## Fixes, ranked (gain measured on prototypes; costs from their source, none compiled for the M7)
| # | fix | gain | RAM, flash, time |
|---|---|---|---|
| 1 | CW blanker: let the mean rise while blanking, and stop after a few ms; test at 20-40 dB and in the crash test | strong CW from under 0.25 to 1.00 | none, a few lines, none |
| 2 | PSK31: a slow AFC with its own search for the signal, squelch at 0.7 | about 5 dB | the search's size not known |
| 3 | NAVTEX: soft bits, both copies added, the phase held longer; check false text on noise, since it no longer prints `*` | about 1.7 dB, more in fading | 252 B; sorting 7 numbers a character |
| 4 | RTTY: a one-bit sliding sum a tone, a lower squelch | about 0.8 dB at 90 % | 528 B at 45 baud; two adds in place of four multiplies a tone |
| 5 | CW: a filter that follows the speed, chosen on uneven sending as well | not known | about 2 KB as tried |

What can't be closed is not known yet: no gap has been traced to a limit of the radio. The prototypes ran none of our unit tests, and squelch changes 2 to 4 need the noise run before they go in.

## Found on the way
- A trace row at -14 dB for two PSK31 variants (.054 and .994) did not repeat on the same audio (.653 for the second); it is left out, its cause not known. The trace now names its files by container.
- For the owner to record on the radio, when convenient (12 kHz decoder audio, 10 minutes each): CW near 7.030 MHz with strong stations, PSK31 on 14.070, RTTY in a contest or W1AW's bulletin, NAVTEX with the dial on 517.0 kHz USB (30 minutes), a weather fax. CW comes first: it settles fix 1.

## Next
1. The rest of the pass is running unattended: `all.sh list4` in `~/Work/decoder-refs/text`, one table at a time (two fldigi), held during merge checks. Read `out/*-half.jsonl`, `out/*.log`, `all.log`, and fill the tables above.
2. Check the fax table's first lines: its script fixes have not been run.
3. Hell: find why `feed.c`'s `draw_image_mono` hook is not called (no `draw.*` file appeared), then `table.sh WORK hell --half`.
4. `table.sh WORK MODE --noise` for each mode, then the full passes and the other Olivia and Contestia pairs.
