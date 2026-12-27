# Report: window-guard, the review's mends (25 Dec 2026)

Branch `window-guard`. Tested on a computer only: no radio, no firmware build yet. Issue #411.

## Done
1. **Each signal by its own drive.** `dwin_level_t` (`firmware/wattset/drivewin.h`) holds the least and the most a signal has against CW. A window is judged by both, and its edge is set by the most, so no edge is inside. The figures are read from the radio's own audio path in `test_digsend`.

| Signal | Against CW's drive |
|---|---|
| CW, FM | 1.0, 0.875 (the table that was there) |
| TUNE in USB and LSB; CW; FM; RTTY | 1.037 to 1.053; 1.0; 0.875; 1.109 |
| RTTY | 1.109 |
| FT8, FT4, JS8, WSPR, compressor 2 or more | 1.0 to 1.037 from 600 to 2550 Hz |
| The same but WSPR, compressor OFF or our own on | 0.48 to 0.57 |
| Olivia and SSTV, compressor OFF | up to 0.62 |

2. **SSTV** counts from the moment it is armed, before the key-up works its drive out (`Pmr171Sstv_Armed`).
3. **A power call while keyed** leaves the guard on. Every supply read judges the drive in use, whatever put it there. One low read after the lift brings the edge back to the unkey.
4. **17 m lets go over 13.6 V**. 12 m let go over 13.8 V; since @aramder's review of #432 no supply lets it go, until the radio's supply figure is compared with a meter and 12 m is read between 12.0 and 13.8 V. The lift is 2 % of drive for each supply read (80 ms), 1 dB of power or less by the bench table. Step 9 takes about 0.5 s, step 10 about 1 s. The watt protection reads every step. The SWR trip doesn't: its time starts at 0.25 W on the stock's scale, about 1.6 W shown at a trim of 100 (1.1 to 2.7 W at trims 140 to 60), and the edge is 0.30 to 0.35 W. Under that only its count of 25 results in a row works, as in any key-up at that power. From there up a high SWR trips it in about 0.16 s, two steps of the lift.
5. **Tests**: the keyed power calls through the radio's own `RadioManagement_SetPowerLevel`, the supply read through `Pmr171Meters_Tick` to `RadioManagement_WindowDrive`, and from there to the drive.
6. **Pages**: known issues, changelog and manual name what isn't covered.
7. **WSPR beacon**: at the edge from key-up to unkey, never lifted. The page, the screen and the message come from one figure: 0.4 W on 17 m and 0.3 W on 12 m for 0.5, 1 and 2 W. A duty cap that is still over the edge no longer makes a beacon wait, since it cuts nothing.

Also mended, found by the new tests: a factor held inside a window by a cap or a keyed move, under a power set past it, went unseen.

## Commits
- ae53b5893: `origin/batch-12c` (625343c0f) merged in, conflicts in `firmware/Makefile` and `test_pwrfloor_glue.c`.
- a6b578310: the code and its tests.

## Broken copies
Each run in a scratch copy of a6b578310, and each caught by a test that ran and failed:
- by `test_drivewin`: a lift of 40 % at once, 17 m at 13.2 V, a fallen supply not kept;
- by `test_pwrfloor_glue`: RTTY at the old level, the compressor left out, a keyed call taken as a new key-up, a call that jumps the lift, a beacon that lifts, a supply read that changes nothing;
- by `test_meters_glue`: the reads not passed on; by `test_pttstop_glue`: an armed picture not counted;
- by `test_digsend`: RTTY's level in the table back at 1.037.

## Changed expectations in older tests
- `test_pwrfloor_glue`, `tune_limit()`: a TUNE at the power set on 17 m is held at the edge, the tuner's own on its step isn't, so the two differ there. Only that case may differ, and its limits are checked.
- `test_cwstop` did not build on `batch-12c` itself (625343c0f): `Pmr171WsprTx_Stop` had no stand-in there. One line added.

## Not mended, for the next review
- With the TX compressor OFF, or our own on, FT8, FT4, JS8, Olivia and SSTV still go out at about half the drive, far under the watts the screen shows. A WSPR beacon no longer does (window-guard-3).
- TUNE in PSK holds one level, 0.979, and has no guard. TUNE in AM is judged at 1.037 as before; read without AM's own map it swings from 0.003 to 0.90, so its level is not settled.
- The note "WSPR beacon in N s" isn't shown when an earlier one was shown, that beacon was stopped or was a single one, and the next starts with 10 s or less to go: `said` in `due_note()` isn't cleared (found by the new test, not mended).
- `test_drivewin` and `test_pwrfloor_glue` pass with every keyed call allowed to raise, and with `SendCut` without its window part (review part 2, E).
- With the compressor OFF the guard takes steps 15 to 22 on 17 m. At 1500 Hz only 16 to 21 are inside: the least and most cover every TX filter and tone.
- FT8 tones under 300 Hz are not judged well: the filter leaves little of them and the level wasn't settled.
- If the supply can't be read any more after a lift, nothing brings the edge back.
- Olivia, FT4 and the faster JS8 speeds pass through every level for moments at each symbol.
- `drivewin.h` says step 10 on 17 m was read in seven key-ups. The review counts at least eight.

## Read since (@aramder, #432, 25 Dec 2026, range 1, CW, 19 key-ups, no trip)
- 12 m, 24.940 MHz, step 8 at 12.0 V: at the capture's floor three times, under -73.5 dBc on 0.33 W. The lower edge is clean. Step 10: under about -78.
- 12 m, step 9: -50.9 dBc at 12.8 V, -56.6 at 13.2 V (-36.2 at 12.0 V before).
- 15 m, step 5: about -26.5 dBc at 0.56 mW on 21.200 MHz, -28.4 on 21.350. So 15 m gets no row: step 5 is no better place than step 6.
- The radio's supply figure, keyed at 1.7 to 1.9 A, against the supply's terminals: 0.02 V low at 12.0 V, 0.09 V low at 13.8 V, leads included. A meter at the radio's own socket is still owed.

## For the bench (@aramder, a dummy load, each part with their own yes)
Rows 1 and 4 are done but for 12.4 and 13.6 V, and row 5 in part (above).

At 12.0 V, CW, 3 s, the peak and the whole hump at half the frequency:
1. 12 m, 24.940 MHz: step 8 three times (the edge, never read by itself) and step 10 three times.
2. 12 m: drives 0.084 and 0.094 of full, once each.
3. 17 m: step 8 twice more.
4. 12 m, step 9, at 12.4, 12.8, 13.2 and 13.6 V.
5. The radio's own supply figure beside a meter at its power socket, at 12.0, 13.2 and 13.8 V, receiving and keyed. Its error isn't known.
6. On a build with this guard: 17 m, step 9 at 13.8 V, a 3 s key-up: does the lift click, and does the power reach the step's?

Steps 1 to 4 need a build without the guard, or one of the powers it leaves alone.

## window-guard-3: the second review's mends
Code: 26b168fb5, on 6527b487c, which merges `origin/batch-12c` f79a67be3 (no conflict; f53c5130d is not in it).
- **TUNE** is judged by the mode it goes out in, in `win_level()`. `test_digsend` reads each one from the audio path.
- **WSPR beacon**: the audio path gives it the TX compressor's default gain and ALC decay, and neither reads nor changes the user's setting. `Pmr171Ft8_TxAudio` answers 2 for a beacon. In `test_digsend` its samples are the same with the compressor OFF, 0 to 12, custom and our own at 1, 5 and 10. In `test_pwrfloor_glue` the drive and the page's figure are the same for all of them, on 9 bands, both ranges, 5 rows and 3 supplies. The message's figure was right before; the audio was not.
- **The note** says the seconds left (F2). **`Pmr171EepromCal_MoveFactor`** has a test, `move_factor()`.
- **Build rules**: `test_fdvair` and `test_ambench` did not build on 7d68c082b. The first lacked `drivewin.c`. The second counts the writes of the drive factor: `RadioManagement_WindowDrive` made a fifth, which makes AM's map after it, so the count is now 5. That is a changed expectation, for the reviewer.

Each mend undone in a scratch copy (exit 1: the test ran and failed):
- beacon gain by the setting: test_digsend exit 1, digsend: 2724 checks, 124 failed
- beacon decay by the setting: test_digsend exit 1, digsend: 2724 checks, 64 failed
- beacon not told apart: test_send_glue exit 1, test_send_glue --wspr: 3062376 checks, 766401 failed
- 10 s always in the note: test_send_glue exit 1, test_send_glue --wspr: 3062376 checks, 5 failed
- TUNE in FM and CW as USB: test_pwrfloor_glue exit 1, pwrfloor glue: 802338 checks, 59 failed
- TUNE in RTTY as USB: test_pwrfloor_glue exit 1, pwrfloor glue: 802338 checks, 19 failed
- the guard by the compressor in a beacon: test_pwrfloor_glue exit 1, pwrfloor glue: 802338 checks, 552 failed
- a keyed move not guarded: test_pwrfloor_glue exit 1, pwrfloor glue: 802338 checks, 6 failed
- a keyed move takes the new factor: test_pwrfloor_glue exit 1, pwrfloor glue: 802338 checks, 314 failed

Tests on 3163fad1c, whose code is 26b168fb5's: 25 programs, 0 failed. The ARM syntax check: 754 files, 0 errors, in each of the normal, developer and receive-only builds.

## Next
The two images (queued), then `batch-12c` fast-forwarded to this branch, then the merge check.
