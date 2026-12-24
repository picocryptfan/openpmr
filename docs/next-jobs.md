# Next jobs (3 Dec 2026, triage, refreshed 13:02 UTC)

Roadmap items not marked Done, from `docs/roadmap.md`, against `docs/reports/`. Radio need: none, rx (receive only), flash, TX (with the owner), owner (their word). Items 1, 3 and 6 are Done and left out. Running or merged in the last day, left out of the top eight: crypt-keys, hop-core, crypt-core, swr-sweep, swr-ui, ui-tidy.

## Items

- 2 Chips, 8 keys, 9 runner, 4 restore drill, 5 first boot: chips named except SPI4 device, codecs, display chip, PHY (`board-chips`); the 15 and 16 Dec 2026 close-up photo sets (another unit, `board-photos-cam`, `board-photos-mic`) read an MSi001 at the SPI4 LO, a WM8731-family codec and a LAN8720 PHY, still to confirm on this unit; matrix, encoder, runner built (`keys`, `encoder`, `swd-runner`). Left: power button, key names, the drill and first boot. Needs flash and owner OK.
- 7 Display driver: ST7789V and panelsim (`panel-ui`, `main-screen`). Left: confirm on the radio (`panel-diag-run`). Needs flash.
- 10-12 Receive chain, audio, calibration: switching, PLL, SAI2, codec, 73-setting import built (`rx-switch`, `spi4-pll`, `audio-out`, `eeprom-import`). Left: PLL part name, mute and amp bits, first run, `eeprom-cache`. Needs receive only.
- 13 IQ balance: not started. Left: stock calibration, then auto balance. Needs receive only.
- 14 Noise tools, 15 filters, AGC: UHSDR's own under new labels (`rx-dsp`, `rx-panels`). Left: spectral NR, NB counter, manual notch, PEAK rename, 50 Hz passband tuning, narrow CW, WDSP AGC, receive EQ. Needs nothing (host), then receive and the owner's ears.
- 16 Meters, 18 USB audio, 19 coverage: ADC reads, USB/SDR id, dial reaches 2 GHz (`adc-meters`, `usb-glue`, `tune-limits`). Left: S-meter, audio on a PC, receive chain above HF. Needs receive only.
- 17 CAT, channels, 47 scanning, 49 backup: CAT, store, 1.1 range read, scan engine, web JSON backup built (`cat-fix`, `channels-ui`, `scan-memories`). Left: Open Repeater import in the web app, device runs, USB stick copy. Needs nothing (import), flash.
- 20 TX bound: 10 rows (`tx-bound`, `tx-policy`). Left: three widenings (`tx-bound-2`), band-pass override reads. Needs receive only.
- 21 PTT and PA, 22 protection, 30 TX tests: key paths, trip, TOT built (`tx-protect`, `tx-fixes`, `protect-trace-4`). Left: PA enable and bias, real steps, CW offset, runs, range test. Needs TX, owner present.
- 23 Lock and TX range, 24 region: built (`tx-policy`). Left: the three-way range setting (`tx-bound-2`), device run. Needs flash.
- 25 Built-in tuner: planner, auto-tune core and glue built, relay writes on in builds after test.11 (`tuner`, `setup-trace-5`, #133). Left: SWD reads of the relay codes on exp 5 and 6 and a relay seen to move on a radio, then tunes keyed up on the radio. Needs receive only, then TX.
- 26 VSWR scan: sweep and screens built (`swr-sweep`, `swr-ui`). Left: saved sweeps, export, measured lowest power. Needs TX.
- 27 CW keyer, split, fan: keyer, CW CAT, fan built (`cw-cat`, `settings-fork`). Left: TX EQ, compressor, monitor, presets. Needs nothing (host), then TX.
- 28 Compatibility tests, 29 USB stick: stick update built, never run (`usb-update`, `install.md`). Left: a test per program, one stick run. Needs flash and TX.
- 31-35 Modern display: scenes, key bar, mode screens, mockup (`main-view`, `swr-ui`, `ui-modes`, `layouts-3`). Left: device look, launcher polish, layout picks. Needs flash and owner.
- 36-38 CW and RTTY decoders, presets, keyboard: host-tested, typed CW, QRSS and DFCW beacon and Koch sender glued to the keyer (`cw-text`, `cw-cat`, `cw-glue`). Left: RTTY decoder, USB keyboard glue, Bluetooth. Needs nothing (glue), then receive and TX.
- 39 GPS, compass, time: module and web view built (`gps-trace`). Left: sensors, sun times, bearing. Needs receive only.
- 77 SPI flash on PG3: not read. Left: id, read-only copy, file area. Needs owner OK.
- 40 Audio player, recorder: not started. Left: Bluetooth and stick audio, recording. Needs flash.
- 41 FM broadcast: `firmware/fmchip`, seek, presets (`broadcast-fm`). Left: chip name, device run. Needs owner photo.
- 42 Hopping, 43 encryption: designed, core, hop pattern, sealed packets, hop runner and sync built, seal-and-open and receive-hopping glue merged (`crypt-core`, `crypt-glue`, `hop-glue`, `hop-sync`). Left: ARM builds of the glue, Keys screen, TX hops and bursts, on-air test. Needs receive only, then TX.
- 44 Q-CHAT, LoRa, ALE, Doppler: nothing to port; new work only if wanted. Needs owner.
- 45 Bluetooth, 46 Ethernet: traced (`uart-trace`, `bt-link`). Left: baud test, SPP or BLE, LAN page; the PHY reads LAN8720 on another unit's photos (`board-photos-mic`). Needs receive only.
- 48 Stock settings, 50 VOX and power: traced and forked (`settings-trace-2`, `settings-fork`, `vox-fixes`). Left: last dialogs, device check. Needs receive only.
- 51 Open protocol, 75 web app, 56 Hamlib: protocol, USB, settings, web app, `hamlib-check` built (`oproto-usb`, `settings-proto`, `web-app`). Left: Bluetooth and network carriers, LAN serving, flrig test. Needs nothing, then receive.
- 52-54 Apps: native toolkit not designed. Left: design, Linux app, Android app. Needs nothing, then an Android phone.
- 55 Internet remote: designed (`link-plan`). Left: pairing, WireGuard, Opus. Needs nothing (host).
- 86 Spots: POTA and WWFF built in the web app, untested on the radio (`docs/coverage.md`). Left: the cluster, after receive. SOTA left out (the owner, 3 Dec 2026). Needs nothing.
- 57 FreeDV, 76 mode arena, 58 FT8 and FT4, 59 JS8: arena, FT8 and JS8 engines, rx, tx, glue, screens, web built (`ft8-rx`, `ft8-tx`, `js8-rx`, `js8-tx`, `js8-web`). Left: FreeDV check and screen, RADE, FT2, device runs. Needs receive, then TX.
- 60 APRS, 62 WSPR: modem, rx, tx, KISS, WSPR host, glue, screen built (`aprs-modem`, `aprs-tx`, `wspr-glue-2`, `wspr-screen`). Left: device runs, the M7 decode time (`pmr171_wspr_time`), WSPR beacon, map, GPS-timed beacon. Needs receive only, then TX.
- 61 Data modes: codec2 modes, int16 LDPC decoder and ARQ session built on the host (`datac-host`, `datac-ldpc`, `arq-host`). Left: the radio's side, the app's transfer page. Needs nothing (host), then receive.
- 63 satellite, 66 SSTV: built with glue, host-tested (`sat-track`, `sstv`). Left: device runs, SSTV picture store. Needs receive only.
- 64 emergency profile, 67 speech, 68 languages, 83 M17, 85 tracking: not started. Need nothing (64, 83 the owner picks).
- 65 Logbook, 69 analyser views: web log built (`web-log`). Left: SPI flash storage, impedance (bounded by scalar detectors). Needs nothing.
- 78 Small decoders: Hell, NavTex, DSC built with glue; WeFax built, host-tested (`decoders-glue`, `wefax`). Left: device runs. Needs receive only.
- 79 Browser modems, 80 Winlink, 81 QSL, 82 contest logger: not started (80 after 60 and 79). Need nothing.
- 84 T9: module host-tested, no glue in the fork yet (`t9-text-2`). Left: a key on each keypad, device check. Needs nothing (glue), then flash.
- 70 Release: checklist in `RELEASE.md`. Needs the owner's word.
- 71 DMR: module seen in photos (`dmr-trace`). Left: UART driving, TX path. Needs receive, then TX.
- 72 TBR-119 and Q900, 73 own bootloader, 74 fork submodule: later. Need a unit or the owner.

## The eight jobs that need nothing from the radio or the owner

Beta 1's jobs (`docs/release-1-roadmap.md`) go before these eight.


1. Native app design (52-54): the toolkit choice with reasons, what a page can't do. The goal is full control from a phone or laptop. Small.
2. Tuner trace and core (25): static read of the stock's tuner and its SWR trigger, then a host-tested core. The tuner is on the done list. Small to medium.
3. Passband filters, receive EQ and TX EQ with compressor, as host cores (15, 27): improves receive and TX audio, unblocks the screens. Medium.
4. Spectral NR, NB counter and manual notch on host with recorded noise (14): the owner's two complaints about the stock. Medium to large.
5. Data modes with our own ARQ (61): the "free data" goal, no other software. Large.
6. Open Repeater import, QSL and contest logger in the web app (47, 81, 82): fills the coverage list on the laptop side. Medium.
7. SSTV and WeFax host modems (66, 78): two coverage rows with the same arena pattern as FT8. Medium each.
8. Satellite Doppler from GPS time and TLE, host and web (63): a coverage row, small and self-contained. Small to medium.
