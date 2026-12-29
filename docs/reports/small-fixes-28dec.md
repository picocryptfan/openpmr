# small-fixes-28dec: the small faults the reviews left

28 Dec 2026, branch `small-fixes-28dec` from master d769e132b. No radio, no probe, no firmware build. The brief's branch name `small-fixes` was taken by the merged job of 10 Dec, which is still on GitHub, so this one has a name of its own.

## What each item came to

| Item | Now | Where |
|---|---|---|
| 1 `UiDriver_SaveForRestart` twice | already mended | 035b30e3e (23 Dec) |
| 2 A failed settings write in receive | already mended | cbf2de43e (22 Dec): the save tells its first failed write, tries are 60 s apart, then one a day, and the screen says so once |
| 3 Scan on the AM or FM channel already tuned | already mended | 03b56037a (23 Dec) |
| 4 `ft817_put` and a refused byte | already mended | 03b56037a |
| 5 Spectrum windows | mended here | 28a7eae56 |
| 6 `cat_dispatch.h`'s comment | mended here | d5e67965b: 0x54's comment had drifted from `region` to `chan_mode`; the mode rule's comment agrees with the code |
| 6 `builds-run.sh` and `<test>.d` | already done | it removes `<test>.d` with the test before each build; no copy made, nothing changed |
| 7 The link's check and a channel's "TX off" | already mended | 03b56037a: refusal 64 in the link's reply |
| 8 Channels from a file | mended here | 2840383cf, manual and changelog b4eb5e911 |
| 9 The 205 ms pass | cause not known; a reading below | - |

**The earlier mends, checked.** Each was taken out of a scratch copy of b4eb5e911, and its test ran and failed: 1 `test_restart_save` line 148; 2 `test_save_result` (the result forced to OK; the wait between tries out; the receive-only condition out: "keyed or a key-up asked for: nothing written"); 3 `test_chanrecall_glue` line 191; 4 `test_catptt_glue` line 1166; 7 `test_linktxoff_glue` line 90.

**Item 7, does the radio refuse anyway?** Yes, by the code: `radio_management.c` 1212-1224 and 1897-1900 refuse the key-up with `TXR_CHAN_TX_OFF`, whatever asked for it.

**Item 5.** Cosine, Blackman and Nuttall took 1 from the quotient, not from the length. Bartlett and Welch had their middle half a sample off (found by the new test, not in the brief). `test_fftwin` checks all eight windows at 512 and 1024 samples against their formulas and on a tone: 10 of 16 failed on master's code, 0 of 16 now. Side lobes went from -7, -27 and -30 dB to -23, -68 and -93 dB for cosine, Blackman and Nuttall. No user sees a change: the spectrum always uses Hann, which was right, and the first three stay out of the PMR-171 build.

**Item 8.** The radio's CHAN_INFO (`memmap.h` `MEMMAP_CHAN_FIELDS`) has no DCS, power level or step size. It does keep power as a step or in watts, so a CHIRP file's watts are kept up to 20 W. The import of a CSV and the repeater list now say what is left out and for how many channels (`notKept` in `web/channels.js`). The list before a write already said it per channel (7b0aac0a4). Manual 05's wrong line ("step, level and DCS") went on 26 Dec (8c6a1d9d3); its line now adds that the app can set the power, and manual 08 has a short part on files.

## Near transmit, for a TX review

Nothing changed here. Items 2, 4 and 7 were on master already, and this branch touches none of their files. `cat_dispatch.h` has a comment moved and nothing else.

## Item 9: the longest pass

Known: 205.3 ms on 19 Dec, when FT8 was closed with MODE back to FM, all of it inside `Pmr171UiKeys_Poll` (`ft8-stall.md`, step 4). The staged uncover was 17 ms of it at most. A band pick with no FT8 took 95 ms in the same poll.
From reading: in that one poll the radio can close the FT8 screen, change the mode (filters, noise reduction, all of the mode's display), move the dial (oscillator, filter relays, display) and start the uncover. I found no single wait on that path near 205 ms; the relay strobe is 10 ms a coil. How long the drawing and the filter set-up take can't be read from the code.
The timers that split it have been in the image since ft8-stall-2 and -4. No report has a reading of them, and `run.py diag` stops at word 48. The reading, receive only, TX lock on:

1. Address: `arm-none-eabi-nm` on the installed image's ELF, symbol `pmr171_linkdiag`. Words are 4 bytes, from 0.
2. FT8 open on 20 m for 20 s. Write 0 to words 23, 25 and 48 to 77 (RAM only, as the run of 19 Dec did for its maxima).
3. MODE, pick FM. Read 79 words from the address (`mdw`).
4. Repeat steps 2 and 3 three times, then once each for a band pick (80 m to 20 m in FM) and for opening FT8.

| Word | Longest ms of | Read it as |
|---|---|---|
| 25, 23 | the pass; the key poll | 25 far over 23: outside the key poll |
| 48 | the whole mode change | near 23: the mode change; then 49 or 50 says which part |
| 49, 50 | its mode set and display; its dial move | 48 less both: the dial memory and decoder picks |
| 51-54 | the mode screen's open, close, draw, list | 52 near 23: the screen's close |
| 55 | the decoder's open or close | outside the key poll |
| 64, 66 | a key that opened, or closed, a list or panel | 66 holds 48 when the pick came from the Modes list |
| 68-76, even | the list, panel, apps grid, uncover, cover | parts of 64 and 66 |

If 23 is near 205 and none of 48, 52, 64 and 66 is, the time is in the rest of the poll (the key line, the apps and mode screens' own polls), which has no timer yet. A settings page turned over also holds the loop; `pmr171_autoroll[1]` has its ms, so read it too.

## Checks, on b4eb5e911

test_fftwin 0 failed of 16, test_cat, test_restart_save, test_save_result 24/24, test_chanrecall_glue, test_catptt_glue, test_linktxoff_glue, test_pttrefuse 2688 checks, test_txchain: all pass. `web/test` 964 of 964. ARM syntax check: 7 files, 0 with errors. Not run: the firmware build, the full host suite, panelsim, the page in a browser.
Next: the firmware build through the queue: `fw small-fixes-28dec test_fftwin test_cat`. Then item 9's reading on the radio. STATUS lines 133 to 135 still list items 1 to 8 as open.
