# 10. What it doesn't do yet

One list of what works in part, what is coming and what is for a later version, as of 23 Dec 2026, for the image test.13 will be made from. Each line points to the chapter that has the detail. The words are the ones in the [contents page](README.md): works in part, built, coming (an open pull request, not in any build) and later (planned or left out, nothing built).

## Works in part

| Feature | What is missing |
|---|---|
| Power and the radio's power meter | The meter reads far below the real output until you set the Power meter scale. Steps are not watts. SSB, AM and DIGI haven't been measured at full power. ([5](05-transmitting.md)) |
| SWR reading | The radio showed no SWR where an outside tuner read 1.9, and the scale doesn't change SWR. The SWR trip has been seen once, on 60 m at an SWR of 4. ([6](06-protections.md)) |
| CW power | In test.11 about 10 W at step 25 where FM gave 23 to 25 W. Builds after it gave 16.7, 18.7 and 15.1 W on 80, 40 and 20 m on a second radio. ([5](05-transmitting.md)) |
| FM on 6 m from 30 MHz | A key-up can put out several watts at any step. On 10 m, FM follows the step on the PMR-171 with pull request #318 (tested on a computer only). ([5](05-transmitting.md)) |
| Receive | The S-meter isn't checked against a known signal. Noise reduction hasn't been listened to. Some frequencies show birdies, and the waterfall shows marks while you tune. ([9](09-troubleshooting.md)) |
| Settings app | Seen on a radio, with drawing faults on some screens. The rows added since test.11 are built, not seen. ([4](04-settings.md)) |
| Digital modes | PSK31, APRS and NAVTEX showed no decode when chosen from a client. FT8, FT4 and JS8 decoded real signals on the radio on 10 Dec 2026, receive only; sending them on the radio has not been tried, JS8 messages written on the radio's own keys included. Those keys type no accented letters, and the text INFO sends can't be changed. CW heard nothing in that run, and RTTY, PSK31 and APRS were not run. The JS8 word list stops at 15,600 words and the grid squares; any other word shows as "?". ([7](07-modes-and-apps.md)) |
| The USB audio panel | Built, not tested with a PC. ([3](03-keys-and-screens.md)) |
| Channels | A channel's power step can come back stale after an older build changes it. ([9](09-troubleshooting.md)) |
| Calibration trims | Shown read only, so a wrong imported trim can't be corrected from OpenPMR. ([4](04-settings.md)) |
| The apps | The web app's pages other than connecting, control, settings and the update have no radio test on record. ([8](08-the-app.md)) |

## Built, not yet seen on a radio

Written and tested on a computer. [Chapter 7](07-modes-and-apps.md) and [chapter 4](04-settings.md) say which. In short: the scope and waterfall code, the key changes of test.10 and test.11, the RADIO, MUSIC, A-CALL, APRS, HFSS, TEXT, ABOUT and GPS apps, scanning, ATU control, the SWR sweep, GPS time and grid squares, satellite pass tracking, logging and ADIF, channel sets by region, FT8, FT4, JS8, WSPR, Olivia and Contestia, DSC, SSTV, WeFax and Hellschreiber, the web app's stock-radio backup and SWR sweep view, and encryption and frequency hopping with their Settings groups. <!-- TX -->

The radio's own tuner: in builds after test.11 holding TUNE starts a tune, and the relays are driven ([chapter 5](05-transmitting.md)). On 23 Dec 2026 a long search moved the relays on a second radio, into a 50 ohm load on 40 and 20 m (measured by @aramder); it hasn't matched an antenna yet. <!-- TX -->

Also in builds after test.11, tested on a computer: one power setting in watts, 80 m held to about 20 W at the top step, the KEYER app (it can't send yet), and power held down as the PA gets hot or after long sending. <!-- TX -->

## Coming: open pull requests

Not in any build. The pull request's number is the source.

| What it does | Pull requests |
|---|---|
| FX.25 sent on packet, off by default (the code that receives FX.25 and IL2P is written, but the radio doesn't use it yet) | #182, #183, #186 |
| FM on 10 m follows the power step | #318 |
| Drive values for 2 m and 70 cm; transmitting there stays refused | #333 |
| A new store for settings and channels | #6, #123 |
| Going back to the stock firmware from the app | #331 |
| A USB keyboard's F1 and F2 as PA and BAND, as on the stock firmware | #387 |

<!-- TX -->

## Later: planned, nothing built

| Feature | Note |
|---|---|
| VHF and UHF transmit | Refused with a reason until the power meter work is done. <!-- TX --> |
| Custom TX regions | Planned. Regions today are the choices in Settings › Transmit: IARU 1, 2 and 3, Canada and the United States. <!-- TX --> |
| Transmitting while hopping, hop sets from memories | Refused. <!-- TX --> |
| DMR | Groundwork only. D-STAR, Fusion, P25 and NXDN are listed as later, with no design. |
| Bluetooth and phone control, the LAN page, an Android app | Planned, after the Linux app. |
| The Windows and Mac desktop apps | Not scheduled; Mac is last priority. |
| Writing a stock backup back to a stock radio | Planned. |
| More data modes: MFSK, THOR and DominoEX, FreeDATA | Not built. Olivia and Contestia are built (chapter 7). |
| JS8 sending from the web page, ATAK output, a mesh dashboard, the JS8Call API bridge | Left out for now. |
| Subspace decoding and JTTY | Left out for now. |
| RDS on the broadcast FM screen | The chip's part isn't confirmed. |
| Editing calibration values in the Settings app | Read only today. |
| The Settings app taking over the rest of UHSDR's menu | In progress. |
| Q900 and TBR-119 | The tables are keyed by model, but no unit has been tried. |
| Our own bootloader | Not scheduled. Sector 0 stays untouched. |

<!-- TX -->

## Not planned

Winlink through Pat and ARDOP, VARA and VarAC, M17, propagation and solar data. Later, with nothing built: TCI for SDR programs, SOTA spots in the app, flight and boat tracking. `docs/coverage.md` and `docs/deferred-features.md` give each one's reason and what would bring it back.

<!-- source: README.md, docs/deferred-features.md, docs/reports/stable-plan.md, docs/coverage.md, the chapters above, gh pr list (20 Dec 2026) -->
