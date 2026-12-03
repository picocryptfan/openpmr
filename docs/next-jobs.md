# Next jobs (3 Dec 2026, triage)

Roadmap items not marked Done, from `docs/roadmap.md`, against `docs/reports/`. Radio need: none, rx (receive only), flash, TX (with the owner), owner (his word). Items 1, 3 and 6 are Done and left out. Running or merged in the last day, left out of the top eight: crypt-keys, hop-core, crypt-core, swr-sweep, swr-ui, ui-tidy.

## Items

- 2 Chips: BK4819, expanders, NOR, accelerometer named (`board-chips`); SPI4 device, codecs, display chip, PHY open. Left: close-up photos. Needs owner.
- 4 Restore drill: runner and rows built (`swd-runner`, `device-runs`). Left: the run. Needs flash and owner OK.
- 5 First boot: image built and pin-checked (`first-boot`, `full-pins`). Left: run, restore. Needs flash and owner OK.
- 7 Display driver: ST7789V, panelsim (`panel-ui`, `main-screen`). Left: confirm on the radio (`panel-diag-run`). Needs flash.
- 8 Keys, encoder, power button: matrix and encoder traced (`keys`, `encoder`). Left: power button and nine key names over SWD. Needs rx.
- 9 SWD runner: tested on a stand-in. Left: runs on the radio. Needs rx.
- 10 RF receive chain: switching, expanders, SPI4 PLL, BK4819 (`rx-switch`, `spi4-pll`, `expander-rx`). Left: PLL part name, device check. Needs rx.
- 11 IQ and audio SAI2: start-up matches the stock (`audio-sai`, `audio-out`, `codec-bus`). Left: mute and amp bits, audible check. Needs rx.
- 12 Calibration: format, import of 73 settings, EEPROM guard (`calib-format`, `eeprom-import`). Left: the first run, `eeprom-cache`. Needs rx.
- 13 IQ balance: not started. Left: stock calibration, then auto balance. Needs rx.
- 14 Noise tools: UHSDR's NR, NB, notch, PEAK, panels (`rx-dsp`, `rx-panels`). Left: spectral NR, NB counter, manual notch, PEAK rename, ear tests. Needs nothing (host), then rx and the owner's ears.
- 15 Filters, AGC: tables unchanged, labels (`rx-dsp`). Left: 50 Hz passband tuning, narrow CW, WDSP AGC, receive EQ. Needs nothing (host), then rx.
- 16 Meters: battery, PA temperature, SWR read (`adc-meters`). Left: S-meter, thresholds. Needs rx.
- 17 CAT, channels: CAT, channel store, 1.1 range read, UI built (`cat-fix`, `channels-ui`, `cat-spectrum`). Left: device run of channels. Needs flash.
- 18 USB audio: composite and USB/SDR id (`usb-glue`, `rx-config`). Left: audio on a PC. Needs rx.
- 19 Coverage 100 kHz-2 GHz: dial reaches it (`tune-limits`). Left: receive chain above HF. Needs rx.
- 20 TX bound table: 10 rows (`tx-bound`, `tx-policy`). Left: three widenings the owner took (`tx-bound-2`), band-pass override reads. Needs rx for the reads.
- 21 PTT, PA, power steps: key paths and checks (`tx-protect`, `tx-fixes`). Left: PA enable and bias, real steps, CW offset in the check. Needs TX.
- 22 TX protection: trip, TOT, battery, temperature built (`tx-protect`, `protect-trace-4`). Left: run. Needs TX.
- 23 Lock and region settings: built (`tx-policy`). Left: TX range setting of three (`tx-bound-2`), device run. Needs flash.
- 24 Region and band plans: built (`tx-policy`). Left: device run; plan on screen is 0.4. Needs flash.
- 25 Built-in tuner: not built. Left: trace of the stock tuner and its auto trigger (`setup-trace-5`), then a host core. Needs nothing, then TX.
- 26 VSWR scan: sweep and screens (`swr-sweep`, `swr-ui`). Left: saved sweeps, export, lowest power measured. Needs TX.
- 27 CW keyer, split, RIT/XIT, fan: keyer and CW CAT built (`cw-cat`, `settings-fork`). Left: TX audio EQ, compressor, monitor, presets. Needs nothing (host), then TX.
- 28 Compatibility tests, 29 USB stick: update built (`usb-update`, `install.md`), never run. Left: a test per program, one stick run. Needs flash and TX.
- 30 TX tests and range test: not run. Needs TX, owner present.
- 31-35 Modern display: scenes, key bar, mode screens, mockup (`main-view`, `swr-ui`, `ui-modes`, `ui-apps`, `layouts-3`). Left: device look, launcher polish, the owner's layout picks. Needs flash.
- 36 CW and RTTY decoders: decoder and ITA2 encoder host-tested (`cw-text`, `cw-cat`). Left: RTTY decoder on the radio. Needs rx.
- 37 Preset messages: `firmware/cwtext` and web buttons (`cw-text`). Left: keyer glue. Needs nothing.
- 38 CW keyboard: queue and web box built. Left: USB keyboard glue, Bluetooth. Needs nothing, then rx.
- 39 GPS, compass, time: GPS module and web view (`gps-trace`, `ft8-rx` clock). Left: sensors on the radio, sun times, bearing. Needs rx.
- 77 SPI flash on PG3: not read. Left: id, read-only copy, file area. Needs owner OK.
- 40 Audio player, recorder: not started. Left: Bluetooth and USB stick audio, recording. Needs flash.
- 41 FM broadcast: `firmware/fmchip`, seek and presets (`broadcast-fm`, `radio-trace`). Left: chip name from a photo, device run. Needs owner photo.
- 42 Hopping, 43 encryption: designed (`hop-crypt-design`), core, hop pattern built (`crypt-core`, `hop-core`), keys running. Left: glue, on-air test. Needs TX.
- 44 Q-CHAT, LoRa, ALE, Doppler: nothing to port. Needs owner (new work only if wanted).
- 45 Bluetooth module: traced (`uart-trace`, `bt-link`, `bt-modes`). Left: baud and throughput test, SPP or BLE. Needs rx.
- 46 Ethernet remote: not started. Left: PHY name, LAN page. Needs owner photos.
- 47 Scanning: engine, UI built (`scan-memories`, `channels-ui`). Left: Open Repeater import in the web app, device run. Needs nothing (import), flash.
- 48 Stock settings, 50 VOX and power: traced and forked (`settings-trace-2`, `settings-fork`, `vox-fixes`, `rx-power`). Left: the last dialogs, device check. Needs rx.
- 49 Backup: web JSON backup built (`channels-proto`). Left: USB stick copy. Needs flash.
- 51 Open protocol: protocol, USB, settings over it built (`open-protocol`, `oproto-usb`, `settings-proto`). Left: Bluetooth and network carriers. Needs nothing, then rx.
- 52-54 Apps: design not written for the native toolkit. Left: design with reasons, Linux app, Android app. Needs an Android phone for the last.
- 75 Web app: built, Web Serial, demo radio (`web-app`, `web-settings`, `web-spectrum`, `web-log`). Left: LAN serving (46), views as modes land. Needs nothing.
- 55 Remote over the internet: designed (`link-plan`). Left: pairing, WireGuard, Opus. Needs nothing (host), then network.
- 56 Hamlib and flrig: `hamlib-check` against 4.7. Left: flrig test, device. Needs nothing.
- 86 Spots: not started. Left: POTA, SOTA, cluster in the web app. Needs nothing (after receive and panels).
- 57 FreeDV: in the image. Left: check on the radio, RADE in the web app. Needs rx.
- 76 Mode arena: built (`ft8-host`, `coverage-checks`). Left: RAM placement in the glue. Needs flash.
- 58 FT8 and FT4: engine, rx, tx, web (`ft8-host`, `ft8-rx`, `ft8-tx`, `ft8-web`). Left: device run, FT2. Needs rx, then TX.
- 59 JS8: host modem and tables (`js8-host`). Left: glue, dictionary size. Needs nothing, then rx.
- 60 APRS: modem, rx, tx, KISS built (`aprs-modem`, `aprs-rx`, `aprs-tx`, `kiss-tnc`). Left: device runs, map in the apps. Needs TX.
- 61 Data modes: not started. Left: codec2 data modes, our ARQ, web. Needs nothing.
- 62 WSPR: host, glue, screen built (`wspr-host`, `wspr-glue`, `wspr-screen`). Left: GPS-timed beacon on air. Needs TX.
- 63 Satellite Doppler, 64 emergency profile: not started. Need nothing (proposals, the owner picks).
- 65 Logbook, 66 SSTV, 67 speech, 68 languages, 69 analyser views: web log built (`web-log`); rest not started. Need nothing; 69 is bounded by scalar detectors.
- 78 Small decoders: Hell, NavTex, DSC host and glue (`decoders-host`, `decoders-glue`). Left: WeFax. Needs nothing.
- 79 Browser modems, 80 Winlink, 81 QSL, 82 contest logger: not started. Need nothing (80 after 60 and 79).
- 70 Release: checklist in `RELEASE.md`. Needs the owner's word.
- 71 DMR: module seen on the photos (`dmr-trace`). Left: UART driving, TX path. Needs rx, then TX.
- 72 TBR-119 and Q900, 73 own bootloader, 74 fork as submodule: parked until a unit or a need. Needs owner.
- 83 M17: not started. 84 T9: module and glue built (`t9-text`, `t9-text-2`). 85 Flight and boat tracking: later. Need nothing.

## The eight jobs that need nothing from the radio or the owner

1. Native app design (52-54): the toolkit choice with reasons, what a page can't do. The goal is full control from a phone or laptop. Small.
2. Tuner trace and core (25): static read of the stock's tuner and its SWR trigger, then a host-tested core. The tuner is on the done list. Small to medium.
3. Passband filters, receive EQ and TX EQ with compressor, as host cores (15, 27): improves receive and TX audio, unblocks the screens. Medium.
4. Spectral NR, NB counter and manual notch on host with recorded noise (14): the owner's two complaints about the stock. Medium to large.
5. Data modes with our own ARQ (61): the "free data" goal, no other software. Large.
6. Open Repeater import, QSL and contest logger in the web app (47, 81, 82): fills the coverage list on the laptop side. Medium.
7. SSTV and WeFax host modems (66, 78): two coverage rows with the same arena pattern as FT8. Medium each.
8. Satellite Doppler from GPS time and TLE, host and web (63): a coverage row, small and self-contained. Small to medium.
