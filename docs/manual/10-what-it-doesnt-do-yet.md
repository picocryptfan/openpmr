# 10. What it doesn't do yet

One list of what works in part, what is coming and what is for a later version, as of 20 Dec 2026 on `master`. Each line points to the chapter that has the detail. The words are the ones in the [contents page](README.md): works in part, built, coming (an open pull request, not in any build) and later (planned or left out, nothing built).

## Works in part

| Feature | What is missing |
|---|---|
| Power and the radio's power meter | The meter reads far below the real output until you set the Power meter scale. Steps are not watts. SSB, AM and DIGI haven't been measured at full power. ([5](05-transmitting.md)) |
| SWR reading | The radio showed no SWR where an outside tuner read 1.9, and the scale doesn't change SWR. The SWR trip has been seen once, on 60 m at an SWR of 4. ([6](06-protections.md)) |
| CW power | About 10 W at step 25 where FM gave 23 to 25 W; the cause isn't found. ([5](05-transmitting.md)) |
| FM on 10 m from 28 MHz | A key-up can put out several watts at any step. ([5](05-transmitting.md)) |
| Receive | The S-meter isn't checked against a known signal. Noise reduction hasn't been listened to. Some frequencies show birdies, and the waterfall shows marks while you tune. ([9](09-troubleshooting.md)) |
| Settings app | Seen on a radio, with drawing faults on some screens. The rows added since test.11 are built, not seen. ([4](04-settings.md)) |
| Digital modes | PSK31, APRS and NAVTEX showed no decode when chosen from a client. FT8, FT4 and JS8 decoded real signals on the radio on 10 Dec 2026, receive only; sending them on the radio has not been tried. CW heard nothing in that run, and RTTY, PSK31 and APRS were not run. The JS8 word list stops at 10,800 words. ([7](07-modes-and-apps.md)) |
| The USB audio panel | Its rows drive nothing yet. ([3](03-keys-and-screens.md)) |
| Sideband choice for digital modes | It works, but the choice is lost at power-off. ([7](07-modes-and-apps.md)) |
| Channels | A channel's power step can come back stale after an older build changes it. ([9](09-troubleshooting.md)) |
| Calibration trims | Shown read only, so a wrong imported trim can't be corrected from OpenPMR. ([4](04-settings.md)) |
| The apps | The web app's pages other than connecting, control, settings and the update have no radio test on record, and that includes the dashboards, the front panel, the receive controls, the hub and the Hamlib (rigctld) server. A real tablet has not been tried. ([8](08-the-app.md)) |

## Built, not yet seen on a radio

Written and tested on a computer. [Chapter 7](07-modes-and-apps.md) and [chapter 4](04-settings.md) say which. In short: the scope and waterfall code, the key changes of test.10 and test.11, the RADIO, MUSIC, A-CALL, APRS, HFSS, TEXT, ABOUT and GPS apps, scanning, ATU control, the SWR sweep, GPS time and grid squares, satellite pass tracking, logging and ADIF, channel sets by region, FT8, FT4, JS8, WSPR, Olivia and Contestia, DSC, SSTV, WeFax and Hellschreiber, the web app's stock-radio backup and SWR sweep view, and encryption and frequency hopping with their Settings groups. <!-- TX -->

## Coming: open pull requests

Not in any build. The pull request's number is the source.

| What it does | Pull requests |
|---|---|
| One power setting in watts, from the per-unit power table | #66 |
| Holds 80 m to about 20 W at the top step | #50 |
| Recalls a channel's saved mode and side exactly, and its follow-ups | #98, #108 |
| Drives the tuner's relays; tunes by the TX frequency; tunes at the band's readable power step; keeps a tune's best set on a time stop; starts auto tune only from a reading of at least 0.25 W forward | #113, #104, #133, #138, #135 |
| The meter: HF correction curve, the power average restarting at each key-up, shown watts from a bench fit | #107, #163, #198 |
| FX.25 and IL2P on packet, send off by default | #170, #179 to #183 |
| A voice keyer and the KEYER app | #164, #165, #171, #190 |
| The SWR sweep read from the radio, with return loss and bandwidths | #160, #166 |
| CW power that follows the pitch | #130 |
| The app reconnecting by itself after a replug | #95 |

<!-- TX -->

## Later: planned, nothing built

| Feature | Note |
|---|---|
| VHF and UHF transmit | Refused with a reason until the power meter work is done. <!-- TX --> |
| The radio's own tuner tuning | Relays untested; tunes held off. <!-- TX --> |
| Custom TX regions | Planned. Regions today are the choices in Settings › Transmit: IARU 1, 2 and 3, Canada and the United States. <!-- TX --> |
| Transmitting while hopping, hop sets from memories | Refused. <!-- TX --> |
| DMR | Groundwork only. D-STAR, Fusion, P25 and NXDN are listed as later, with no design. |
| Bluetooth and phone control, the LAN page, an Android app | Planned, after the Linux app. |
| The Windows and Mac desktop apps | Not scheduled; Mac is last priority. |
| Writing a stock backup back to a stock radio | Planned. |
| The app's phone layout | Not part of the dashboard work yet; under 40 rem the earlier phone layout stays. |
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
