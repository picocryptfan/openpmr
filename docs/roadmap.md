# Roadmap

Current as of 29 Nov 2026 15:55 UTC. It wins over older plans, the handoff's six steps included. This is the project's one numbered to-do list; the status file points here. The owner sets the goals; the order is the coordinator's, and the owner can move anything.

Goals, in the owner's words (27 Nov 2026):
- "fully open-source firmware for this radio ... based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default".
- "opensource firmware working with tx lock and unlock in the settings page, and a region select."
- Of the stock firmware: "we will emulate the functionality, and make heavy improvements"; its encryption and frequency hopping "are features we will keep and improve on."
- "an android app and a linux app so you can use all the radios features over bt, usb, or networking on a bigger screen, touch on non touch device."
- "freedv, js8call and ft8 full functionality, aprs, and free data."
- Done (29 Nov 2026): "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software." The list it is measured against: `docs/coverage.md`.

Rules for the order: what a feature builds on comes first; every release is tested on the radio; TX always stays inside what the filters and PA cover, and that bound is never a setting. FT8, JS8Call and FreeDATA work from 0.3 with their usual PC programs over USB audio and CAT, as compatibility; 0.7 brings them onto the radio and into our web app, with no other software. Routes, budget and screens: `docs/coverage.md` (column "our route"), `docs/reports/coverage-design.md`, `docs/screen-plan.md`, `docs/link-plan.md`.

| release | what it proves | items | needs from the owner |
|---|---|---|---|
| done | UHSDR H7 builds; CAT and channel modules; stock features listed; flash layout and guard | `docs/reports/` | |
| 0.1 boots | our firmware runs on the radio, shows its screen, reads its keys; stock restore proven | 1-9 | device hours; OK for each flash write; board photos |
| 0.2 receives | every band the stock covers, with its noise, filter and balance tools | 10-19 | device hours |
| 0.3 transmits | TX inside the bound, SWR protection, tuner, VSWR scan, the lock and region settings | 20-30 | present for TX tests (no dummy load, the user, 29 Nov 2026: our filter relays are checked against the stock's over SWD first) |
| 0.4 modern display | a new screen design that every later feature is built on | 31-35 | look and layout choices |
| 0.5 stock apps | each stock app kept and improved | 36-50, 77 | |
| 0.6 apps | the web app over USB and the network; Linux and Android apps for what a page can't do | 51-56, 75 | an Android phone or tablet to test on |
| 0.7 digital modes | FreeDV, FT8 and FT4, JS8, APRS, data modes, on the radio and in the web app | 57-62, 76, 84 | |
| 0.8 extras | proposals, picked by the owner | 63-69, 78-82 | your picks |
| 1.0 public | a release others can use | 70 | your word (`LAUNCH.md`) |
| later | | 71-74, 83 | |

## 0.1 boots

1. Done: pin map from the stock image, `docs/pin-map.md`; the TX-side pins wait on an SWD check.
2. Done in part: chips from the stock image, `docs/reports/board-chips.md`: BK4819 transceiver on SPI2, eight I2C GPIO expanders, SPI NOR flash, an accelerometer. Still open: the SPI4 device, the codecs, the display controller and the Ethernet PHY, from later jobs and board photos. The first photos (28 Nov 2026) give the board's sections and an unfitted ALL_BAND_TX / HW_VERSION strap table (`docs/hardware-reference.md`); the chip markings need close-ups.
3. Done: the stock bootloader checks only the app's stack pointer before jumping (`docs/stock-firmware.md` gap 7); our image passes.
4. Restore drill over SWD: the stock app written back to sectors 1-9 from the backup, verified, booted. The flash backup doesn't hold the calibration: row `eeprom-cache` saves the stock's copy first (item 12).
5. First boot: our image with TX compiled out, a heartbeat read over SWD, then a restore. The image is built and checked (`docs/reports/first-boot.md`, `tools/build-uhsdr.sh firmware-pmr171-boot`); the run waits on the owner's OK. The full image has a pin check too (`docs/reports/full-pins.md`): UHSDR's OVI40 start-up drove 110 pins, some of them TX-side (PA9 among them); it now touches 18 allow-listed pins and no TX-side pin at start-up.
6. Done: 16 MHz HSE, SYSCLK 400 MHz (the chip's marking suggests silicon rev V, which would allow 480 MHz and 20% more DSP time: confirm by SWD first), PC13 holds power, battery on PA6 (`docs/hardware-reference.md` § Hardware). The power button goes with item 8.
7. Display driver for the fitted panel, with UHSDR's screens on it. The ST7789V is a UHSDR display type in the fork, and `tools/panelsim/` draws its screens on the host as pictures (`docs/reports/panel-ui.md`); UHSDR's own main screen and spectrum draw there too, three scenes checked (`docs/reports/main-screen.md`); the panel: ST7789V on SPI2, 320x240, RGB565, its start-up table in `docs/hardware-reference.md` (`docs/reports/board-io.md`).
8. Keys, encoder and power button. The 28-key diode matrix on six lines and three key pins are traced and read by our image (`docs/reports/keys.md`); the tuning encoder (PD4, PD5) is wired too (`docs/reports/encoder.md`); the power button and nine key names wait on an SWD read with keys held.
9. SWD runner: written and tested against a stand-in (`tools/swd/run.py`, `docs/device-runs.md`); not yet run on the radio.

## 0.2 receives

10. RF receive chain: synthesizer, mixer or transceiver chip, band and filter switching, attenuator, preamp. Switching and filter edges traced from the stock image (`docs/reports/rf-switch.md`); the BK4819's frequency path is open. The bus and the eight expanders' stock start-up are in, with TX-side bits held at receive and EEPROM writes refused at the bus (`docs/reports/expander-bus.md`); receive filter switching is in too (`docs/reports/rx-switch.md`), off until the unit's model value is set; the Si5351 runs in the stock's receive state, and it turns out not to be the receive LO (`docs/reports/synth.md`, `synth-match.md`): the SPI4 PLL tunes receive on every range, and our image now tunes it (`docs/reports/spi4-pll.md`: LO = tune frequency, plus a 132 MHz IF below 64 MHz; the part is not yet named). The BK4819 is set up for receive with its transmit writes refused; the stock never tunes it in receive (`docs/reports/bk4819.md`). Expander 4's receive bits are driven.
11. IQ and audio over SAI2 (one stereo codec, likely pin-set, no control bus), speaker and headphone. The SAI start-up matches the stock's and a check holds it (`docs/reports/audio-sai.md`); mute and amplifier bits are open.
12. The unit's calibration (frequency, S-meter, voltmeter, PA bias, IQ, power per band, SWR coupling) is in UHSDR's config store on an I2C serial EEPROM, not in flash (`docs/reports/calib-format.md`). The EEPROM is a 24xx at 0xA8 on the soft I2C bus PH7/PH8 (`docs/reports/eeprom-guard.md`). Our firmware never writes it (the writers are compiled out and a build check holds that); the stock's copy is saved over SWD (row `eeprom-cache`) before any full-firmware run, then the calibration ids are read. Sector 14 holds the stock's channels and APRS, DMR and network settings; `firmware/calib/` parses them for import. Our firmware reads the calibration once at boot and imports the 73 settings whose UHSDR meaning and range match (`docs/reports/eeprom-import.md`); the others wait on the stock's setup screens; not yet run on the radio.
13. IQ balance: the stock calibration first, then UHSDR's automatic balancing.
14. Noise tools: NR, NB, notch and peak, at least as good as the stock's. The stock's are UHSDR's own under its DSP panel (`docs/reports/rx-dsp.md`); its slider ranges are traced next (`docs/briefs/rx-panels.md`). Improved (asked by the user, 29 Nov 2026): a choice of UHSDR's two NRs, LMS and spectral, with their settings, beyond the stock's one strength; the NB's threshold and time constant; a manual notch with its width; each mode keeps its own settings. The spectral NR's CPU cost is measured on the radio before it becomes a default. The owner (30 Nov 2026) found the stock's NB seems to do nothing: ours shows how many pulses it blanked, so you can see it working, and is tested on recorded impulse noise (ignition, power line, fence). The owner also found the stock's NR "sounds underwater everywhere" (UHSDR's LMS NR, default strength 160 of 200) and PEAK unclear: ours needs an NR that lowers the hiss without the watery sound (a spectral NR such as WDSP's EMNR, judged by ear with the owner), a gentler default, and PEAK named for what it does, a CW tone filter that follows the CW pitch by itself. The owner's by-ear baseline of the stock's audio (filter width, AGC, IFG, RFG, AMP, volume, tone, NR), and what ours must beat: `docs/reports/audio-stock.md`.
15. Filters: every stock bandwidth (to 4.8 kHz) and UHSDR's wider set; AGC. The stock's filter and AGC tables are UHSDR's unchanged, renamed by passband edges, with SSB to 10 kHz (`docs/reports/rx-dsp.md`): the work is labels and defaults. Improved: passband tuning, the low and high cut each set in 50 Hz steps from filters designed on the radio instead of the fixed paths, and dragged on the web app's waterfall; the last width kept per mode; UHSDR's four filter slots per mode on the filter key; CW filters narrower than the stock's 300 Hz; WDSP AGC's decay, hang, slope and threshold beside the presets; a receive EQ of five or more bands in place of bass and treble.
16. Meters: S-meter, battery, PA temperature.
17. CAT over USB-C (`firmware/cat`), channel memories (`firmware/channel`); the stock PC software works unchanged. The stock's spectrum over CAT (0x39) is polled: one 512-point frame per request, 520 bytes on USB and 84 on Bluetooth (`docs/reports/spectrum-trace.md`); ours only flags it (job `cat-spectrum`). DJ0MZ's PanCAT web app (Q900 and PMR-171, open source) drives the same CAT over Web Serial at 115200 with a panadapter and waterfall; `hamlib-check` tests ours against its frames. Our USB-C device has the stock's ids and strings and sends A5 A5 packets to our CAT and the rest to UHSDR's FT-817 driver (job `usb-glue`, merged). Channels over protocol 1.1 (range read, tagged set), the host mapping and the web module: (`docs/reports/channels-proto.md`); on the link in the fork, and channel mode, storing, naming and editing on the radio itself: `docs/reports/channels-ui.md` (host tested, built; a device run next).
18. USB audio. USB/SDR (config id 436, default receive audio) picks receive audio or I/Q for the radio-to-PC stream (`usb-glue`); its RF long press comes with `rx-config`.
19. Coverage 100 kHz-2 GHz in every stock receive mode, WFM included. The dial, band keys and CAT now reach 100 kHz-2 GHz (`docs/reports/tune-limits.md`, 29 Nov 2026); the receive chain above HF is still to do. The stock's WFM is UHSDR's FM at 5 kHz deviation, a name and a MODE long press away (`docs/reports/rx-dsp.md`), offered on every band with no band test (`docs/reports/spectrum-trace.md`); broadcast FM is item 41.

## 0.3 transmits

20. The TX bound table: what the filters and PA actually cover. Built as a fixed table in `firmware/txpolicy/` with provisional rows 1.8-54, 144-148, 300-400 and 420-450 MHz (`docs/reports/tx-policy.md`); the PA limits need an SWD read or board photos to firm them up. Board labels (owner's photos, 30 Nov 2026; `docs/hardware-reference.md`, TX filter bank): 1.8-2.0, 3.5-4.0, 4.8-5.2, 7-7.3, 13.5-15.3, 17-24, 24.5-31.7 and 50-70 MHz, LPF80, 131-200 and 400-480 MHz, LPF300 and LPF400. So the 1.8-54 MHz row runs over stretches no filter is labelled for (31.7-50 MHz: under the 50-70 MHz filter, a 32-35 MHz signal's second harmonic is in its passband; 30 m and the Canadian 60 m channels have no label of their own), and the 2 m and 70 cm rows are narrower than the 131-200 and 400-480 MHz labels. Next, a tx-bound job: tie the stock's filter switching (`docs/reports/rf-switch.md`) to these labels and propose each row with its evidence; narrowing merges, widening waits for the owner's word. Done (`docs/reports/tx-bound.md`, merged 30 Nov 2026): 10 rows, all narrower than before: 1.8-2.0, 2.7-5.2, the 60 m channels, 6.0-7.3, 9.0-15.3, 16 to just under 30, 45-54, 144-148, 330-400 and 420-450 MHz; DMR TX only in 144-148 and 420-450. The stock keys the VHF/UHF PA for 118-225 and 300-520 MHz (74-520 with region ALL) and the HF PA for anything else, so our PTT takes the PA from the row. Widening proposals for the owner (330-480, 118-174, 54-70 MHz) are in the report. Next: the bound also reads the band-pass entry, which some model and region settings override (three read-only SWD steps in the report).
21. PTT from mic, key, CAT and VOX; TX/RX switching; PA enable and bias; the real power steps (gap 3). With it: power outside UHSDR's own band table (UHSDR caps it at 5 mW; on this board the hardware bound decides), and the CW offset added in the TX check.
22. SWR protection with the stock's threshold setting, plus PA temperature, low battery and TOT. The stock's TOT-TIMER is 40-60 s or off, default 60 s, and unkeys at the limit (`docs/reports/settings-trace.md`).
23. Built, not yet on a device (`docs/reports/tx-policy.md`): Configuration › TX Lock and Region Lock, both off by default, saved; the check order is the hardware bound, then TX lock, then region lock. The owner, 30 Nov 2026: region lock becomes the TX range setting, Regional, Filters (default) or Wide open (`docs/briefs/tx-bound-2.md` item 5).
24. Built, not yet on a device: Configuration › Region (none by default), band plans for ITU Regions 1-3, Canada and the US, used by the region lock. Showing the plan on screen is release 0.4.
25. Built-in tuner (160-4 m) with the stock's accept threshold (VSWR-TUNER), and a tune started on its own when the SWR goes over a setting (the user, 29 Nov 2026: the stock "lets you adjust when the tuner triggers automatically based on swr"; whether its VSWR-TUNER also does that is still to trace).
26. VSWR band scan: pick a band or set a range, sweep at low power, SWR plot with markers and the best match. Improved: saved sweeps to compare antennas, and export to the apps.
27. CW keyer, split, RIT/XIT, repeater tones, mic/line select, fan control. The stock's fan: PG12 dimmed in software, on at FAN-EN-TEMP and off 1 °C below, four levels with FAN-AUTO (settings-trace); job `settings-fork`. Improved TX audio: an EQ of five or more bands in place of bass and treble, UHSDR's compressor and ALC with their levels on a meter, a monitor to hear our own TX, and audio presets per mode and channel, with a flat preset the digital modes take on their own.
28. Compatibility: USB audio, CAT and PTT tested with WSJT-X, JS8Call, fldigi, Pat with ardopcf, FreeDATA, Mercury and Hamlib, one test per program.
29. Updates by USB stick through the stock bootloader (`FW-NEW.bin`).
30. TX tests, scripted, with the owner present, on the owner's antenna through the ATU (no dummy load). Also a range test of the whole tune range, 100 kHz-2 GHz, at the lowest power on a test image with wide open's ends raised, to find where each PA puts out power (the owner, 30 Nov 2026: "1-520 to start. But we may as well test it all"); the result decides whether wide open grows past 1-520 MHz.

## 0.4 modern display

31. A Linux host build of the screen code, for fast work and screenshot tests without the radio, with a scene for each view in `docs/screen-plan.md`.
32. A screen design system: layout, fonts, colours, themes, readable outdoors.
33. New main screen: frequency, mode, meters, a wider and faster spectrum and waterfall. Built to `docs/screen-plan.md`.
34. A settings page holding every setting, TX lock and region select included. Built to `docs/screen-plan.md`.
35. An app launcher in place of the stock's app list. Built to `docs/screen-plan.md`.

## 0.5 stock apps, kept and improved

36. CW decoder, automatic, with the stock's threshold; RTTY decoder. The web app shows the decoder's text as it arrives, and RTTY's ITA2 encoder is built and host-tested (`docs/reports/cw-text.md`).
37. Preset messages (stock A-CALL: CW and RTTY texts, count, delay). Improved: more slots, fields for callsign, grid and time. The stock's has four texts, each with its own enable (`docs/reports/apps-trace.md`). Built on the host: `firmware/cwtext` with fields {CALL}, {GRID}, {UTC} and {NR}, and the web app's preset buttons; the keyer glue is next (`docs/reports/cw-text.md`).
38. Keyboard for CW and RTTY over USB (as stock) and over Bluetooth. The send queue and the web app's text box are built (`docs/reports/cw-text.md`); the USB keyboard is glue.
39. GPS, compass and time (stock: UTC, position, speed, heading, altitude, attitude). Improved: grid locator, clock set from GPS, sun times, bearing and distance to a station, GPS time out to a PC. The stock's DIR app shows GPS and attitude.
77. The SPI flash on PG3: its id, a read-only copy over SWD (waits on the owner's OK), then a file area for the logbook, recordings and backups (40, 49, 65).
40. Audio player and recorder. Stock MUSIC plays phone music over Bluetooth. Closing MUSIC on the stock leaves the phone connected and playing (the owner, 30 Nov 2026): ours ends it. Improved: Bluetooth audio and sound files on a USB stick, played to the speaker or over TX (recorded messages, voice keyer, sounds), and recording of RX or TX audio.
41. FM broadcast radio app: WFM with presets and station search; stereo and RDS if the processor allows. The stock has a RADIO app for broadcast FM with its own volume, tuned by a separate RDA5807-family chip on PH7/PH8, the bus the expanders and EEPROM share (8-bit address 0x20/0x21), 88.0-108.0 MHz in 100 kHz steps, volume 0-15 in the chip; no presets, stereo or RDS in the image (`docs/reports/dmr-trace.md`, `docs/reports/spectrum-trace.md`). The family does stereo, and some parts RDS, in the chip: a board photo names the part. radio-trace (29 Nov 2026): the stock saves only frequency and volume (no presets), has no mute, seek, stereo or RSSI read, and switches the chip's audio with expander bits; `broadcast-fm` carries it with seek and presets (`docs/briefs/broadcast-fm.md`).
42. Frequency hopping (stock HFSS, GPS-synced, up to 1000 hops/s). Improved: an open, documented hop pattern from a shared key, working between our radios. The stock hops through the stored memory channels in order, Hop Count hops per second (1-1000), once a GPS-ready and a sync flag are set; nothing secret enters the pattern, and each PB5 rising edge (likely the GPS pulse) restarts the pattern; TIM4 is the hop timer (`docs/reports/dmr-trace.md`).
43. Encryption (stock: key setting). Improved: an open, documented cipher with a shared key, working between our radios and apps. The stock's Encryption, Secret Key and OWN/Target ID settings are stored, and nothing but their screen reads them: they change nothing on air (`docs/reports/dmr-trace.md`).
44. Q-CHAT, LoRa, ALE and Doppler tracking are in the manual but not in the V3.7.6 image, and MESSAGE is an icon (index 5 of 12) that opens nothing: the app list's switch sends it straight to its exit (`docs/reports/radio-trace.md`). Nothing to port. Each is new work if wanted; LoRa needs a radio chip the board isn't known to carry.
45. Bluetooth module: audio, microphone, control, and the phone apps the stock works with. A baud and throughput test of the module's UART first; SPP or BLE is chosen from it.
46. Ethernet network remote over the LAN, with no cloud account (gap 6). It serves the web app and the protocol over HTTP and a WebSocket, so any browser can use it, iOS included.
47. Scanning, which the stock lacks: memory, band and priority channel. Confirmed: the stock's only sweeps are the VSWR scan and the DMR stack's own (`docs/reports/apps-trace.md`). Repeater directory import from the Open Repeater list (CC0) in the web app, written to memories over the link. Scan engine, MEM mapping and the web app's Memories view: `docs/reports/scan-memories.md` (host tested; fork glue next; the directory import is still to do). Skip per channel travels in the 1.1 channel flags (`docs/reports/channels-proto.md`). The web app's Channels view, which replaces the Memories view and sets skip per channel or in bulk: `docs/reports/channels-web.md` (demo tested; on a radio once the fork glue lands). The fork glue: memory scan in channel mode, band scan in VFO mode, long UP or DOWN, the S-meter stop level a setting: `docs/reports/channels-ui.md` (host tested, built; a device run next).
48. The rest of the stock settings with no UHSDR match (`docs/stock-firmware.md` §3); defaults and ranges from the image (gaps 1, 2, settled for the SET menu by settings-trace). Jobs `settings-fork` (lights, fan, sleep, key beep) and `settings-trace-2` (the dialogs and what's left).
49. Settings and channel backup to a USB stick. The web module's JSON backup with model and checksum, and a restore that lists its changes first (`docs/reports/channels-proto.md`).
50. VOX, auto-sleep and the other power settings.

## 0.6 apps

51. One open, versioned protocol for control, audio, spectrum and waterfall, over USB, Bluetooth and the network, beside the stock CAT. The spectrum is a push stream, its rate and points set by the client; audio on USB and in the LAN WebSocket, none on Bluetooth (`docs/link-plan.md`; the link's PTT path: `docs/reports/oproto-fix.md`). Settings, keys and the front panel over the protocol, in the web app: `docs/reports/settings-proto.md`.
52. App design: the web app first (75); native Linux and Android apps only for what a page can't do (QSL signing, telnet clusters, the internet tunnel, linked repeaters); iOS uses the LAN page. The native apps' toolkit is chosen in the design, with its reasons. Settings, keys and the front panel over the protocol, in the web app: `docs/reports/settings-proto.md`.
75. The web app: one page on Web Serial over USB, and the same page served by the radio on the LAN (46); spectrum, waterfall, control and the digital modes' screens (`docs/link-plan.md`; filter set and spectrum scale: `docs/reports/oproto-fix.md`).
53. Linux app: what a page can't do (52), touch and mouse. Settings, keys and the front panel over the protocol, in the web app: `docs/reports/settings-proto.md`.
54. Android app: the same, over USB, Bluetooth and the network. Settings, keys and the front panel over the protocol, in the web app: `docs/reports/settings-proto.md`.
55. Remote operation over the internet, self-hosted, no cloud. WireGuard inside our own app, so nothing else is installed. A pairing mode (the user, 29 Nov 2026): one OK on the radio pairs a device, a paired device reconnects from anywhere with no new OK, and the radio lists paired devices and revokes them. Tailscale can't run on the radio (its chip has no OS), but on an always-on home PC or Pi it reaches the radio's LAN page with nothing more from us.
56. Hamlib and flrig support, so other programs control the radio. Hamlib 4.7 already has drivers for the PMR-171 (model 40001) and the Q900 (40002): frequency, mode, VFO, PTT and split at 115200; `hamlib-check` tests our CAT against it on the host.

## 0.7 digital modes

57. FreeDV: 1600 and 700D, already in the image, checked on this radio; RADE in the web app.
76. The mode arena: one shared working area of about 256 KiB in the H743's spare RAM banks, used by one large mode at a time (FT8, FT4, JS8, WSPR, FreeDV, SSTV pictures). Host-built and tested, `firmware/arena/` (`docs/reports/ft8-host.md`); where it lives in RAM is the glue's.
58. FT8 and FT4: decode and send on the radio with ft8_lib in the mode arena (76), and in full in the web app. Host-built and tested: ft8_lib 2.0 as a submodule, the slot engine, the decode list and the QSO sequencer in `firmware/ft8/` (`docs/reports/ft8-host.md`); the fork glue and the web app's view are next.
59. JS8: its modem built on FT8's code; on the radio alone too (the user, 29 Nov 2026: band activity, heartbeats and directed messages on the screen, typed with T9, 84), the full chat in the web app. Modem, messages and station tables host-built and tested, `firmware/js8/` (`docs/reports/js8-host.md`); the glue and the dictionary's size on the radio are next.
60. APRS: 1200 baud on VHF FM and 300 baud on HF, GPS position beacons, messages, a station list, a map in the apps. The stock's APRS is APRS-IS over the cellular module, not on air (`docs/reports/apps-trace.md`). The modem, AX.25, KISS and APRS cores are written and host-tested; the fork glue is next (`docs/reports/aprs-modem.md`).
61. Data modes: codec2's data modes with our own ARQ in the web app; FreeDATA itself through 28's compatibility test.
62. WSPR beacon timed by GPS. WSPR decode in the mode arena (76), in 16-bit.

## 0.8 extras (proposals: the owner picks)

63. Satellite mode with Doppler correction from GPS time and position.
64. An emergency profile: one press sets a chosen channel and mode, starts a position beacon, saves battery.
65. Logbook on the radio, kept on the SPI flash (77), with ADIF export in the web app.
66. SSTV send and receive on the radio, pictures in the web app.
67. Frequency and mode read out in CW or speech, for operators who can't see the screen. Speech from the browser in the web app.
68. Screens in other languages.
69. Antenna analyser views from the VSWR scan: impedance and bandwidth where the hardware can measure them.
78. Small decoders on the radio: Hellschreiber, NavTex, DSC and WeFax. Hell, NavTex and DSC built on host in `firmware/hell`, `firmware/navtex` and `firmware/dsc` ([decoders-host](reports/decoders-host.md)); the fork glue and WeFax to come.
79. Modems built for the browser: fldigi's, ardopcf, Mercury, FST4 and the other WSJT modes.
80. A Winlink mail client in the web app (after 60 and 79).
81. Spots, DX cluster, QSL and activations (POTA, SOTA) in the web app.
82. A contest logger in the web app.

## 1.0 public

70. Release checklist (`RELEASE.md`), source with every binary (GPLv3), on the owner's word only.

## Later

71. DMR, with D-STAR, Fusion, P25 and NXDN in the same item. The stock carries a whole DMR and dPMR stack and starts it only when PI9 reads high at boot (the add-on module); the stack is a third-party module SDK that drives no DMR chip, only a few GPIOs, and sends replies on USART1 that nothing answers, so a fitted module would be a complete board of its own, or DMR doesn't work in V3.7.6; a photo of the module would tell (`docs/reports/dmr-trace.md`). The photos settle it (30 Nov 2026): this unit has the module fitted, a shielded board of its own with an LQFP-64 marked SCT3258TD (likely the DMR baseband and vocoder), its own TI AIC3204 codec, an unread QFN, its own oscillators, a u.FL RX input and a u.FL TX output to `P3` ("DMR TX"). So DMR here means driving that module over its UART, and its TX output's path through the filters and PA belongs in the TX bound (item 20).
72. TBR-119 and Q900 support (the user, 28 Nov 2026: flashable on both later), once a unit can be read and tested. Until then, per-model facts are kept in tables keyed by the model id and board variant (`STATUS.md` § Decisions in force).
73. Our own bootloader in place of the stock one: only if the stock one blocks something; a bad one can brick the radio.
74. Make `uhsdr/` a submodule of this repository.
83. M17 on the radio.
84. Predictive text (T9) on the panel's and the hand mic's keypads, with a radio word list and phrase keys, for CW, FT8, JS8, APRS and names (the user, 29 Nov 2026; `docs/briefs/t9-text.md`). The module `firmware/t9` and the hand mic's keypad codes in `firmware/keys` are host-tested; the glue is next (`docs/reports/t9-text.md`).
85. Flight and boat tracking, at a later date (the user, 29 Nov 2026): boats by AIS, aircraft by airband ACARS, or both from the internet in the web app (`docs/coverage.md`, internet apps).

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026): when the owner raises them.
