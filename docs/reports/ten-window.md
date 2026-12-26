# Report: ten-window, 10 m from 29.0 to 29.7 MHz near full power (26 Dec 2026)

Branch `ten-window`, from master 748c18e67. Computer only: no radio; the firmware build is queued. Readings: @aramder, #411 (24 to 26 Dec, one PMR-171, board variant 2, power range 1, CW, a dummy load). 43 dB below the carrier is the limit there; "clean" for an edge is -55 dBc or lower, as in the 17 and 12 m rows.

## Design
**One row**: over 29.000 MHz to the end of the filter's range, inside from over step 12 to under step 20 (a step is this radio's CW step; the row holds the drive). No supply lets it go. A steady carrier inside goes to step 12, never up.

| Step | Read in the stretch at half the frequency (29.30, 29.45, 29.60, 29.69 MHz) | Elsewhere | In the row |
|---|---|---|---|
| 12 | not read by itself | 29.000: -56.3 at 12.0 V, and no line over the limit, mostly swept from 4 to 32 MHz, at 12.0 or 13.8 V, one key-up each | the lower edge, **by inference** from 29.000 |
| 13, 14 | not read by themselves | 29.000: 13 fails at a third and two thirds of the frequency (-39 at 12.0 V, -31.5 at 13.8), 14 at two thirds (-38.6 at 13.8). 28.000: both fail | inside |
| 15 | -47.0 at 29.69, 12.0 V | 28.000: -36.1 at 13.8 V | inside |
| 16, 17 | -39.6 to -42.8; -37.5 to -47.7 | clean at 28.0, 28.5, 29.0 | inside |
| 18 | -41.6 to -44.7 at 13.8 V | clean at the same three | inside |
| 19 | -71 to -73 at 12.0 V, clean at 13.8 V (26 Dec, after the row was made) | clean at the same three | inside: room for a higher supply |
| 20 and up | not read | FM steps 18 to 25 on 28.5 at the analyzer's floor | the upper edge, **by inference** |

- **Why not step 14, one under the window as on 17 m?** At 29.000 MHz it fails at another fraction of the carrier, and 13 does too. Step 12 is the highest one under the window that passed there at both supplies.
- **Why 20 and not 19?** At 29.45 MHz and 13.8 V the line is still at -41.6 on step 18, step 19 is clean there, and a higher supply moves the window up, about one step from 12.0 to 13.8 V. With a figure of -55 or lower for step 19 at both supplies the edge can go down to it.
- **29.0 to 29.3 MHz** was not read: it counts as inside. 29.000 itself was, and is outside.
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

**The low windows: no row.** Steps 5 and 6 (10 to 30 mW) read -34 to -43 dBc at every supply, step 8 -24.5 to -38.2 across the band at 12.0 V, up to 13.2 V. A guard only lowers, so a row needs a clean place below. Step 7 was never read, and 5 and 6 fail. Under step 5 next to nothing goes out. Readings that would give a row: step 7 (and 9 to 11) at 12.0 and 13.8 V.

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

## Bench rows for @aramder (a dummy load, each part with your own yes)
CW, 3 s, 30 s apart, range 1. Rows 1 to 5 on test.16 (44b4e45cc), row 6 on this branch's build; "10 m and 6 m TX" on for the run, off after. Read half the frequency, and the worst line from 4 to 32 MHz. Note the supply each time. After @aramder's review of 26 Dec:
1. Step 12, the lower edge: 29.69 MHz at 12.0 V, three times; then 29.30 and 29.60 at 12.0 V and 29.69 at 13.8 V, once each.
2. 29.60 MHz, steps 13 and 14 at 12.0 V: can the edge be higher?
3. The upper edge. Step 19 passed on 26 Dec at 29.30, 29.45, 29.60 and 29.69 MHz: -71 to -73 dBc at 12.0 V, and clean at 13.8 V. So step 20 has a step to spare at 13.8 V, and the edge stays there. Left: step 20 at 29.45 and 29.69 MHz at the highest supply you're content with, 14.4 V at most.
4. Where the stretch starts: 29.10 and 29.20 MHz, steps 15 to 18 at 12.0 V, then 17 and 18 at 13.8 V.
5. 29.60 MHz, step 7 at 12.0 and 13.8 V, then 28.50: a clean place under step 8?
6. With the row: 29.60 MHz, step 17, then 10 W set: watts, the screen's words, half the frequency. Steps 12 and 20: the watts of the build without it. Step 17 at 29.000 and at 29.001. Keyed, the dial from 28.9 to 29.1 and back: the power drops and stays down. TUNE and RTTY at 29.60.

## Next
The bench rows. TX review: safe to merge. The row's upper end moved after it (review of 26 Dec): the five tests that read it, 0 failed.
