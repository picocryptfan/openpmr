# 10. What it doesn't do yet

What works only in part, what hasn't been seen on a radio, and what isn't built. Each line points to the chapter with the detail.

## 2 m and 70 cm

2 m and 70 cm are receive only. Transmit there isn't in yet. <!-- TX -->

<!-- V/UHF TX: fill in -->

## Works in part

| Feature | What is missing |
|---|---|
| Power and the power meter | The watts come from a curve measured on one radio, so yours may differ. Steps are not watts. SSB with voice, AM and DIGI haven't been measured at full power. ([5](05-transmitting.md)) <!-- TX --> |
| SWR reading | It can read high into a good load. ([6](06-protections.md)) <!-- TX --> |
| AM transmit | Measured on 20 and 80 m only, on a bench. Weak on 6 m and on other board variants than 2. ([5](05-transmitting.md)) <!-- TX --> |
| 10 m and 6 m | Weaker signals away from your frequency can go out too, so transmit there is off until you allow it. ([5](05-transmitting.md#10-m-and-6-m-off-until-you-allow-them)) <!-- TX --> |
| The radio's own tuner | Built. It has moved its relays into a load but not matched an antenna. ([5](05-transmitting.md#the-radios-own-tuner)) <!-- TX --> |
| Receive | The S-meter isn't checked against a known signal, noise reduction hasn't been listened to, and some frequencies show birdies. |
| Digital modes | RTTY, APRS and Hellschreiber haven't been shown to read a real signal, nor has DSC on VHF. FreeDV isn't on the radio: run it on a computer with the radio's USB audio. ([7](07-modes-and-apps.md#every-mode)) <!-- decoder-proof --> |
| Settings app | Some screens have drawing faults. Calibration trims are read only, so a wrong imported one can't be corrected. ([4](04-settings.md)) |
| Channels | A channel's power step can come back stale after an older version changes it. |
| USB audio panel | Not tested with a PC. ([3](03-keys-and-screens.md)) |
| The apps | Pages other than connecting, control, settings and the update have no radio test on record. ([8](08-the-app.md)) |

## Built, not yet seen on a radio

Built and tested on a computer, so treat the first use as a test: the scope and waterfall code, the RADIO, MUSIC, A-CALL, HFSS, TEXT, GPS and KEYER apps (KEYER can't send yet), scanning and the built-in channel lists, the SWR sweep, GPS time and grid squares, satellite tracking, logging and ADIF, going back to stock over the cable, the outside-tuner carrier's newest behaviour, WSPR beacons, Hellschreiber sends, plain DIGI, encryption and frequency hopping, and much of the desktop app. <!-- TX -->

## Not built

| Feature | Note |
|---|---|
| VHF and UHF transmit | See above. <!-- TX --> |
| FX.25 and IL2P on packet | The code is written, and the radio doesn't use it yet. <!-- TX --> |
| Custom TX regions | Regions today are IARU 1, 2 and 3, Canada and the United States. <!-- TX --> |
| Transmitting while hopping, hop sets from memories | Refused. <!-- TX --> |
| DMR | Groundwork only. D-STAR, Fusion, P25 and NXDN have no design. |
| Bluetooth and phone control, a LAN page, an Android app | Planned, after the Linux app. |
| The Windows and Mac desktop apps | Windows builds are untested; Mac is last. |
| Writing a stock backup back to a stock radio | Planned. |
| MFSK, THOR, DominoEX, FreeDATA | Not built. |
| ATAK output, a mesh dashboard, the JS8Call API bridge | Left out for now. |
| Subspace and JTTY decoding, RDS on broadcast FM | Left out for now. |
| Editing calibration values | Read only today. |
| Q900 and TBR-119 | The tables are keyed by model, but no unit has been tried. |
| Our own bootloader | Not scheduled. |

## DMR

DMR voice isn't built. The `.` key opens a DMR screen that is groundwork only, and the stock's DMR menu (call type, time slot, colour codes, IDs, tones) isn't there. Keep the stock firmware if you need DMR.

The stock menu's Q-CHAT and MESSAGE entries, and the phone app that sends text and pictures over Bluetooth, have no counterpart in OpenPMR. MESSAGE does nothing on the stock radio either.

## Not planned

Winlink through Pat and ARDOP, VARA and VarAC, M17, propagation and solar data. Later, with nothing built: TCI for SDR programs, SOTA spots in the app, flight and boat tracking. [coverage.md](../coverage.md) and [deferred-features.md](../deferred-features.md) give each one's reason.

<!-- source: README.md, docs/deferred-features.md, docs/reports/stable-plan.md, docs/coverage.md, the chapters above -->
