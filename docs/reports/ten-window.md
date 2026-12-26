# Report: ten-window, 10 m from 29.0 to 29.7 MHz near full power (26 Dec 2026)

Branch `ten-window`, from master 748c18e67. Computer only: no radio; the firmware build is queued. Readings: @aramder, #411 (24 to 26 Dec, one PMR-171, board variant 2, power range 1, CW, a dummy load). 43 dB below the carrier is the limit there; "clean" for an edge is -55 dBc or lower, as in the 17 and 12 m rows.

## Design
**One row**: over 29.000 MHz to the end of the filter's range, inside from over step 12 to under step 20 (a step is this radio's CW step; the row holds the drive). No supply lets it go. A steady carrier inside goes to step 12, never up.

| Step | Read in the stretch at half the frequency (29.30, 29.45, 29.60, 29.69 MHz) | Elsewhere | In the row |
|---|---|---|---|
| 12 | -60.5 to -69.8 (row 1 below, after the row was made) | 29.000: -56.3 at 12.0 V, and no line over the limit, mostly swept from 4 to 32 MHz, at 12.0 or 13.8 V, one key-up each | the lower edge |
| 13, 14 | clean at 29.60, 12.0 V (row 2) | 29.000: 13 fails at a third and two thirds of the frequency (-39 at 12.0 V, -31.5 at 13.8), 14 at two thirds (-38.6 at 13.8). 28.000: both fail | inside |
| 15 | -47.0 at 29.69, 12.0 V | 28.000: -36.1 at 13.8 V | inside |
| 16, 17 | -39.6 to -42.8; -37.5 to -47.7 | clean at 28.0, 28.5, 29.0 | inside |
| 18 | -41.6 to -44.7 at 13.8 V | clean at the same three | inside |
| 19 | -71 to -73 at 12.0 V, clean at 13.8 V (26 Dec, after the row was made) | clean at the same three | inside: room for a higher supply |
| 20 and up | -68.8 to -72.1, up to 14.4 V (rows 3 and 6) | FM steps 18 to 25 on 28.5 at the analyzer's floor | the upper edge |

- **Why not step 14, one under the window as on 17 m?** At 29.000 MHz it fails at another fraction of the carrier, and 13 does too. Step 12 is the highest one under the window that passed there at both supplies.
- **Why 20 and not 19?** At 29.45 MHz and 13.8 V the line is still at -41.6 on step 18, step 19 is clean there, and a higher supply moves the window up, about one step from 12.0 to 13.8 V. With a figure of -55 or lower for step 19 at both supplies the edge can go down to it.
- **29.0 to 29.3 MHz** counts as inside: step 17 fails at 29.20 (row 4). 29.000 itself is clean and outside.
- **Only half the frequency** was read near full power (within 1.5 kHz of it). Other fractions there aren't known.
- **Each signal by its own least and most drive**, the table that is there: CW and TUNE in CW 1.0; FM and its TUNE 0.875; RTTY 1.109; TUNE in USB and LSB 1.037 to 1.053; FT8, FT4, JS8, WSPR, Olivia, SSTV and Hellschreiber 1.0 to 1.037 from 600 to 2550 Hz, less at the filter's ends. FM made by the BK4819 doesn't follow the drive, so the guard leaves it and its figure alone. On the PMR-171 all FM on 10 m goes the other way.
- **Voice**: SSB and AM pass through every level, so no drive keeps them out. A cap at step 12 would hold their peaks under this window, not out of the lower ones, and cost most of the power. Not built. PSK31, FreeDV and a computer's sound aren't covered, as on 17 m.
- **The tuner's own tune and the SWR sweep** on a step of their own keep it, as on 17 m.
- **Range 0, other models and variants**: no row, nothing changes. No protection, TX range or default changes: TX on 10 m stays off.

**The dial.** 17 and 12 m have a row for the whole band, so only a band change crossed an edge. Here the dial does:
- Set by hand or by a program, then keyed: the drive is worked out at the key-up from the TX frequency. Nothing to change.
- Split with XIT: that sum takes the other VFO's dial without XIT (up to 1.2 kHz), so until its first supply read (80 ms) a key-up could have the wrong side of 29.0. Mended: during the key-up's switch the drive is asked at the frequency that goes out.
- RIT moves only receive.
- Keyed: each move goes through `Pmr171EepromCal_MoveFactor` before the frequency changes: the edge on the way in, never up on the way out.
- The screen: the power on the main screen is drawn again only when the dial leaves a measured band, so it would go on showing 10 W over 29.0. Mended: when the guard's row changes too, and with XIT counted.

**The low windows: no row.** Steps 5 and 6 (10 to 30 mW) read -34 to -43 dBc at every supply, step 8 -24.5 to -38.2 across the band at 12.0 V, up to 13.2 V. A guard only lowers, so a row needs a clean place below. Steps 5 to 7 fail. Under step 5 next to nothing goes out.

A second row the readings would nearly allow: 28.0 to 29.0 MHz, steps 13 to 15, down to step 12 (12 passed at all three, by 1 dB on 28.5; 16 is clean of half the frequency there). Not built: the brief is the stretch over 29.0.

## Built
- 7c3c2b8dc: the row (`firmware/wattset/drivewin.c`), the BK4819's FM left out, XIT and the redraw, the key-up's frequency in `RadioManagement_SetBandPowerFactor`. a0718fef5: one more test rule. 48708fe96: known issues 4 and 33, the manual, the changelog.
- By the watts table, CW at 29.6 MHz: 5 to 12 W set gives 4.8 W at 12.0 V ("4.8W (10)"), 5 to 15 W gives 5 W at 13.8 V, 20 W gives the band's most. At 29.000 step 12 read 3.8 W, so the screen can say about 1 W too much there. The table's own 10 m frequency isn't in `tools/watts/readings.txt`.
- The outside tuner's carrier goes out at about 5 W in the stretch instead of 7 W ("Tune at about 5 W").
- **Default I chose:** the step kept beside the watts for test.14 and test.15 isn't cut by this row. It would be step 10 for 10, 12 and 15 W on every band (now 11, 12, 14). Those builds start with TX on 10 m off, and never send more than the watts set. In the stretch they, and test.16, have no guard: known issues 33 says so.

## Broken copies
Each in a scratch copy of 48708fe96; the test ran and failed (exit 1):
- `test_drivewin`: the row from 28.0 or from 29.3 MHz; its lower edge at step 14; its upper at 18; let go over 13.6 V.
- `test_pwrfloor_glue` (its `window_guard` part): let go over 13.6 V; the BK4819's FM guarded; the shown power, the shown step or the redraw's flag without XIT; a keyed move not guarded; 10 m's row in the step kept.
- `test_vupower`: the key-up's drive by the TX VFO's dial. `test_pwrwords`: no redraw over an edge. The strip not keeping its state is caught by a build rule, not a run.
- Not caught: the asked power ("(10)") without XIT. It differs only where XIT crosses a band's edge.

## Changed expectations in older tests, for the reviewer
- `test_drivewin`: 29.7 MHz has a row now, 29.0 and 29.700001 have none. `test_pwrfloor_glue`: 29.6 MHz is one of the frequencies that change; the made-up 10 m drive is the bench radio's; `move_factor` allows 1e-6 where 10 m's step 9 is 17 m's edge but for the last bit.

## Tests
On 48708fe96: 42 programs that use the changed files, 0 failed. Among them `test_drivewin` 3,177,139 checks, `test_pwrfloor_glue` 1,844,636, `test_pwrcap_glue` 1,227,812, `test_digsend` 4,775, `test_ambench` 1,400, `test_pwrwords` 60. No full host suite. The ARM syntax check since 748c18e67: 22 files, 0 errors, in each of the normal, developer and receive-only builds.

Out of date before this, not changed: the manual (05, "The radio's own tuner, the outside tuner's carrier ...") says that carrier keeps its own step. Since it runs in watts the guard holds it as a CW key-up.

## Read by @aramder on 26 Dec 2026 (a dummy load, range 1, steady CW about 12 s, 4 to 32 MHz; 31 key-ups, no trip)
Rows 1 to 5 on test.16 (44b4e45cc), row 6 on d253660ec. f/2 and the worst other line, dBc; the limit is -43.

| Row | Frequency, step, supply | Read |
|---|---|---|
| 1, the lower edge | step 12 (2.6 to 3.4 W): 29.69 at 12.0 V three times, 29.30, 29.60; 29.69 at 13.8 V | f/2 -60.5 to -69.8; others -53.8 to -57.2: **passes** |
| 2 | 29.60, steps 13 and 14, 12.0 V | f/2 -66.1 and -69.5; others -53.7 and -53.9. Clean here; at 29.000 both fail, so the edge stays at 12 |
| 3, the upper edge | step 20 at 14.4 V: 29.45 (15.4 W), 29.69 (14.6 W) | f/2 -71.7 and -68.8: **passes** |
| 4, where it starts | 29.10 at 12.0 V, steps 15 to 18 | -66.6, -68.6, -53.4, -74.7: the line is there at 17, under the limit |
| | 29.20 at 12.0 V, steps 15 to 18 | -68.4, -69.9, **-40.6**, -69.3: 17 fails, so the row has to start below 29.2 |
| | 29.10 and 29.20 at 13.8 V, steps 17 and 18 | -70.9, -70.6; -57.2, -62.8 (worst -51.8 beside f/2) |
| 5, low power | step 7: 29.60 at 12.0 and 13.8 V; 28.50 at both | worst -42.1 and -36.3; -28.1 and -31.6: nothing under step 8 is clean, so no low row |
| 6, with the row | 29.60 at 12.0 V: step 17, step 12, step 20 | drive 0.106, 0.106, 0.176: 2.9, 2.7 and 12.0 W; worst -52.9, -54.5, -63.8: **as built** |
| | step 17 at 29.000 and at 29.001 | drive 0.150 (its own, 11.0 W, worst -63.6) and 0.106 (held, 3.8 W, worst **-44.6** at a third of the frequency) |

Just over 29.0 the held drive passed by 1.6 dB only, at a third of the frequency. Read again at 29.001, 29.10 and 29.30 MHz (12 key-ups, #406's image), that line moves 10 to 20 dB between key-ups. Step 11: -57.2 to -62.4, but -51.3 and **-42.3** (fails) at 13.8 V. Step 12: -48.3 to -65.4. Several worst lines are near two thirds, -45.1 to -47.3. Step 11 is no better, so the edge stays at 12: about 3 W at 29.0 to 29.3 MHz can graze the limit, set by hand or held. Not read with the row on: power set in watts, the screen's words, TUNE, RTTY; the host tests hold those.

## Next
The merge check. TX review: safe to merge. The row's upper end moved after it (review of 26 Dec): the five tests that read it, 0 failed.
