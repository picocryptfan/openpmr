# 10. What it doesn't do yet

One list of what works in part, what is coming and what is for a later version, for 1.0-beta1-test.16. Each line points to the chapter that has the detail. The words are the ones in the [contents page](README.md): works in part, built, coming (an open pull request, not in any build) and later (planned or left out, nothing built).

## Works in part

| Feature | What is missing |
|---|---|
| Power and the radio's power meter | The watts come from a curve measured on one radio, so yours may differ. Steps are not watts. SSB with voice, AM and DIGI haven't been measured at full power. ([5](05-transmitting.md)) |
| AM transmit | Measured on 20 and 80 m only, on a bench. Weak on 6 m and on other board variants than 2. Up to test.15, AM in watts asked for a quarter of your figure; test.16 asks for all of it, as the peak of loud speech. Steps 1 to 5 give very little on most bands. ([5](05-transmitting.md)) <!-- TX --> |
| SWR reading | The radio's SWR reads high into a good load, and the scale doesn't change SWR. The SWR trip has been seen on 60 m at an SWR of 4, and on 40 and 20 m over 3. ([6](06-protections.md)) |
| 10 m and 6 m | In any mode on 10 m, and in most modes on 6 m, weaker signals away from your frequency can go out too, so TX there is off until you allow it. Narrow FM on 10 m follows the power you set since #318 (up to test.15 it gave about 15 W or more at any step), tested on a computer only. Voice in narrow FM on 6 m still puts out a few watts at any step. ([5](05-transmitting.md)) |
| Receive | The S-meter isn't checked against a known signal. Noise reduction hasn't been listened to. Some frequencies show birdies, and the waterfall shows marks while you tune. ([9](09-troubleshooting.md)) |
| Settings app | Seen on a radio, with drawing faults on some screens. The rows new since test.11 are built, not seen. ([4](04-settings.md)) |
| Digital modes | PSK31, APRS and NAVTEX showed no decode when chosen from a client. FT8, FT4 and JS8 have decoded real signals on the radio, receive only; of the radio's own sends, FT8 and a packet have been keyed on a bench (25 Dec 2026, an earlier build), JS8 has not, and no station has been recorded decoding any of them. Those keys type no accented letters, and the text INFO sends is yours to write in Settings, Modes. CW heard nothing in that run, and RTTY, PSK31 and APRS were not run. The JS8 word list stops at 15,600 words and the grid squares; any other word shows as "?". ([7](07-modes-and-apps.md)) |
| The USB audio panel | Built, not tested with a PC. ([3](03-keys-and-screens.md)) |
| Channels | A channel's power step can come back stale after an older build changes it. ([9](09-troubleshooting.md)) |
| Calibration trims | Shown read only, so a wrong imported trim can't be corrected from OpenPMR. ([4](04-settings.md)) |
| The apps | The web app's pages other than connecting, control, settings and the update have no radio test on record. ([8](08-the-app.md)) |

## Built, not yet seen on a radio

Written and tested on a computer. [Chapter 7](07-modes-and-apps.md) and [chapter 4](04-settings.md) say which. In short: the scope and waterfall code, the key changes of test.10 and test.11, the RADIO, MUSIC, A-CALL, APRS, HFSS, TEXT, ABOUT and GPS apps, scanning, ATU control, the SWR sweep, GPS time and grid squares, satellite pass tracking, logging and ADIF, FT4, JS8, WSPR, Olivia and Contestia, DSC, SSTV, WeFax and Hellschreiber, the web app's stock-radio backup and SWR sweep view, and encryption and frequency hopping with their Settings groups. <!-- TX -->

The radio's own tuner: from test.13 holding TUNE starts a tune, and the relays are driven ([chapter 5](05-transmitting.md)). On 23 Dec 2026 a long search moved the relays on a second radio, into a 50 ohm load on 40 and 20 m (measured by @aramder); it hasn't matched an antenna yet. <!-- TX -->

Also new in test.13, tested on a computer: one power setting in watts, 80 m held to about 20 W at the top step, the KEYER app (it can't send yet), and power held down as the PA gets hot or after long sending. <!-- TX -->

New in test.14, tested on a computer: the app's front panel keys, Tune, VFOs, scan, preamp and receive audio, the wider Stop, the store's warning screens and Reset store, the new FT8, FT4, JS8 and APRS decoders, and CAT 0x61 to 0x63. <!-- TX -->

New in test.15, tested on a computer: Hold TUNE for an outside tuner, the radio's tune steps by power range, the stock's keys on a USB keyboard, FreeDV's last words, and the stronger PSK31, CW, RTTY, NAVTEX, WSPR and APRS receive. <!-- TX -->

New in test.16, tested on a computer only: the radio's own digital sends with "TX audio from" on mic, WSPR beacons, Feld Hell sends, plain DIGI, the built-in channel lists, going back to an older version or to the stock over the cable, and narrow FM on 10 m. <!-- TX -->

## Coming: open pull requests

Not in any build. The pull request's number is the source.

| What it does | Pull requests |
|---|---|
| FX.25 sent on packet, off by default (the code that receives FX.25 and IL2P is written, but the radio doesn't use it yet) | #182, #183, #186 |
| Drive values for 2 m and 70 cm; transmitting there stays refused | #333 |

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
