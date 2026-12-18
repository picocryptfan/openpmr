# 7. Modes and apps

This chapter says where each mode stands. Which of them transmit is in [chapter 5](05-transmitting.md). The full list of what the project means to cover, with a row each, is `docs/coverage.md` (77 rows).

Sideband is your choice in every mode, digital modes too. USB is the default. FT8, FT4, JS8, WSPR and Olivia work on LSB as well as USB, receive and send. <!-- TX -->

## Picking a mode

Press MODE for the Modes list. Picking a mode turns its decoder on and tunes to its usual frequency, by ITU region: FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz. A mode with no usual frequency on the band you're on stays where it is and says so. The frequency you left a mode at is kept, and each mode remembers its last frequency. Hold MODE for the mode's own settings.

<!-- source: docs/tester-guide.md, docs/public/release-notes-test11.md -->

## Where each mode stands

| Mode | State |
|---|---|
| SSB, AM, FM, NFM, DIGI | Every mode set and read back by CAT and by the link on 10 Dec 2026, receive only. Receive audio was clean on 1 Dec 2026. |
| CW | Keyer and decoder built. The decoder is OpenPMR's own in test.11. CW practice is receive only. |
| RTTY | The decoder ran when chosen from a client, on an earlier build on 10 Dec 2026. |
| PSK31 | Built. A decode did not show when chosen from a client. |
| FT8, FT4 | Built, with free text, directed CQs and compound calls. The sources give no sighting of a real signal decoded on the radio. |
| JS8 | Built. It has never decoded a real signal on the radio. Free text keeps its first word. Its word list holds 10,800 words, and a word outside it shows as "?". |
| WSPR, Olivia | Built. |
| Hellschreiber, NAVTEX, DSC, SSTV, WeFax | Built. The modes list has them. |
| APRS, KISS TNC (1200 baud) | Built. The APRS tile is receive only. A decode did not show when APRS was chosen from a client on 10 Dec 2026. Mic-E, object, item and weather positions show as "no position". |
| FreeDV | Built. |
| DMR | Groundwork only, tested on a computer. |
| WFM | No mode. |

Gap: the sources don't say which of the "built" modes have been seen decoding a real signal on the radio, other than those named. The coverage table's status counts are from 3 Dec 2026.

<!-- source: README.md, docs/public/release-notes-test11.md, docs/coverage.md -->

## Station aids

Built, not yet seen on a radio: scanning, ATU control and the SWR sweep, GPS time and grid squares, satellite pass tracking with Doppler (the app sends the list), logging and ADIF, channel sets by region, and channel backup and restore (Settings › System). The encryption and frequency hopping features from the stock firmware are kept (Settings › Crypt and hopping, and the HFSS tile). Transmitting while hopping is refused. <!-- TX -->

The scope and waterfall are OpenPMR's own code. Some frequencies show birdies, and the waterfall shows marks while you tune.

<!-- source: README.md, docs/tester-guide.md -->

## Not planned

Winlink over VARA and a few other closed or unspecified modes aren't planned. `docs/coverage.md` names each and says why.

<!-- source: README.md, docs/coverage.md -->
