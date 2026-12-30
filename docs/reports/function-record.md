# Function record: what has really worked on a radio

Every function a user of this radio has, and whether it has been seen to work on one. Written 29 Dec 2026 by reading the records; nothing was run for it. 141 functions: 42 worked, 24 worked in part, 17 ran but the result was never checked, 2 failed at their last check, 48 never tried, 8 not there to try.

## Not proven yet, worst first (weights 1 and 2)

1. Voice by the microphone, SSB and FM, listened to on another receiver, and the right sideband: hands, a second receiver.
2. A station heard on 2 m or 70 cm: listening only, with an antenna for it. Transmit there is switched off until its bench rows pass.
3. The front PTT key: hands.
4. The PA temperature trip and the low and high supply cut-offs: hands, a bench supply.
5. CW with paddles, sidetone and break-in: hands.
6. Every front key pressed by hand: hands, nothing sent.
7. A stick after a cut update, and back to stock from the app: hands.
8. The SWR sweep: failed on 29 Dec 2026, being mended. Short key-ups.
9. The radio's own tuner matching an antenna, auto tune and saved matches: hands.
10. Repeater work: CTCSS both ways, tone burst, sending in split or with XIT: a bench or a second receiver.
11. Noise reduction, noise blanker and notches: hands, listening only.
12. The S-meter against a known signal: a signal generator.
13. Bluetooth control and music: hands, a phone.
14. Headphones, headset, hand microphone keys, RS232, USB keyboard: hands, nothing sent.
15. Broadcast FM heard; AGC and IF gain; the key light, brightness, screen sleep and fan; the other panels; storing a channel by hand: hands, nothing sent.
16. RTTY receive on a real signal: listening only.
17. FT8, RTTY and PSK31 sends read by another station, a computer program sending, FT-817 commands from a program: short key-ups.
18. VOX, compressor and mic gain, A-CALL: short key-ups.
19. Frequency hopping between two radios.

**In the stock, not in ours, decided on 29 Dec 2026:** squelch in every mode, GPS data passed to the computer and the call sign at start-up come in 1.1; FT8 from a phone comes with our own app on Android.

## How to read it

- **Shown on a radio** counts only a radio: tests on a computer don't. "Ran, not checked" means it did something and nobody confirmed the result was right. "No record found" means the records were searched, not that it certainly never happened. Without a login named, it is the owner's radio.
- **Matters**: 1, it isn't a radio without it; 2, the stock has it and people use it; 3, the rest.
- **Records**: names such as `radio-check-5` are files in [reports](.). "Rota" is the round-the-clock receive run of 25 to 29 Dec, whose table is kept locally, as are the runs called local. "Test.13 notes" are the [release notes](public/).
- A row changes when a run ends, in the same pull request as the run's report: the date, the image and what was read. An image named by date alone wasn't named in the record used.

## Receive

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| SSB, CW, AM and FM heard on HF | built | **worked in part**: 1 Dec 2026, by ear: clean audio; bands and modes not written down. Every mode set and read back 11 and 22 Dec (radio-check-14, usb-run-5) | hands at the radio | 1 |
| A station heard on 2 m or 70 cm | built | **ran, not checked**: 10 Dec: 2 m FM gives a level, nobody listened (radio-check-4). 23 Dec: 144 to 162 MHz searched, no station, with the receiver at fault that day. APRS, 1,800 s, 0 packets | computer, listening only, with a 2 m/70 cm antenna | 1 |
| 4 m and 6 m receive | built | **never tried**: no record found of a signal heard | computer, listening only | 3 |
| Shortwave AM broadcast | built | **ran, not checked**: 22 Dec: steady AM levels on two time-signal frequencies; not listened to (local run radio-decode-1) | computer, listening only | 3 |
| Broadcast FM (RADIO tile) | built | **ran, not checked**: 23 Dec: the chip reads local stations well above its floor, volume 0; sound not on record | hands, nothing sent | 2 |
| Tuning, steps, typed frequency | built | **worked**: 23 and 24 Dec, test.13: 126 frequencies set and read back over USB; knob turns by the link (radio-check-12). The typed entry by hand: no record found | computer, listening only | 1 |
| Band list, each band keeps its own dial and mode | built | **worked**: 11 Dec, merge 23 and later (radio-check-10, -11) | computer, listening only | 1 |
| VFO A and B, swap, A = B | built | **worked**: 10 Dec by CAT (radio-check-3); 23 and 24 Dec, test.13 | computer, listening only | 1 |
| Split on and off | built | **worked**: 10 Dec (radio-check-2); 22 Dec 50 of 50 (usb-run-5). Sending in split is its own line | computer, listening only | 2 |
| RIT | built | **worked in part**: 10 Dec: offset set, shown in the state words (radio-check-2); not listened to | computer, listening only | 2 |
| Filter widths | built | **worked in part**: 10 Dec by CAT; 15 Dec the 3.2 kHz LSB filter (README). The rest not listened to | computer, listening only | 2 |
| RF gain, preamp A/B | built | **worked in part**: 23 Dec: levels moved with both, measured, on a radio at fault that day (local run rx-amp) | computer, listening only | 2 |
| AGC speeds, IF gain | built | **never tried**: no record found | hands at the radio | 2 |
| FM squelch | built | **worked**: 25 Dec, test.15 code: opened on steady signals, shut on noise (release notes) | computer, listening only | 2 |
| Squelch in every mode (stock EX_SQL) | not there | not there to try: planned for 1.1 (decided 29 Dec) | - | 2 |
| CTCSS on receive | built | **never tried**: no record found | dummy load or another antenna | 2 |
| NFM and WFM | built | **worked in part**: both set and read back (radio-check-14); not compared by ear | computer, listening only | 2 |
| Noise reduction | built | **failed**: 1 Dec: did nothing. Mended (dsp-fix); switched by CAT 10 Dec, not listened to since | hands, nothing sent | 2 |
| Noise blanker | built | **ran, not checked**: 10 Dec: switched by CAT (radio-check-3); not listened to | hands, nothing sent | 2 |
| Notches and peak (DSP panel) | built | **never tried**: no record found since the mend | hands, nothing sent | 2 |
| S-meter | built | **ran, not checked**: moves with the signal; never against a known signal | a signal generator | 2 |
| Signal in dBm | built | **never tried**: no record found | hands, nothing sent | 3 |
| Frequency right | built | **worked in part**: FT8 and WSPR decodes need it close (25 to 29 Dec); no figure on record | computer, listening only | 1 |
| Memory scan, band scan, priority | built | **never tried**: skipped on 22 Dec (local run radio-98); no record found. The stock has no scan | computer, listening only | 3 |

## Screen, keys and sound

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| Main screen, spectrum, waterfall | built | **worked**: 1, 10 and 15 Dec (README, radio-check-14, -16). A tester's froze soon after start (#121, open) | hands, nothing sent | 1 |
| Scope span, range, speed, layouts | built | **worked in part**: layouts by CAT 0x25, 10 Dec (radio-check-5); span and range: no record found | hands, nothing sent | 2 |
| Every front key by hand, press and hold | built | **ran, not checked**: BAND, MODE, SPLIT, R/X, RF, arrows, MENU and knob were pressed by the computer 10 to 11 Dec; the hand checklist of 7 Dec is empty (button-test) | hands, nothing sent | 1 |
| Panels: RIT, CTCSS, USB audio, band, mode | built | **worked**: 10 Dec (radio-check-2, -3), by state words | hands, nothing sent | 2 |
| Panels: Audio, RF and IF, DSP, Spectrum, Power, CW | built | **never tried**: no record found | hands, nothing sent | 2 |
| Settings screens | built | **worked in part**: opened and used; drawing faults known (README, known issue 23) | hands, nothing sent | 1 |
| Apps grid and tiles | built | **worked in part**: grid seen on test.6 and by screen read-back 24 Dec; most tiles never opened on record | hands, nothing sent | 2 |
| Speaker volume and mute | built | **worked in part**: heard 1 Dec; volume 0 read back 11 Dec; the AF hold: no record found | hands, nothing sent | 1 |
| Headphones and headset sockets, handset volume | built | **never tried**: the setting read back 10 Dec; no record of either socket heard | hands, nothing sent | 2 |
| Bass, treble | built | **never tried**: no record found of either heard; tones set and read back by CAT 10 Dec | hands, nothing sent | 3 |
| Key beep | built | **never tried**: no record found | hands, nothing sent | 3 |
| Key light, LED, brightness, screen sleep | built | **never tried**: no record found | hands, nothing sent | 2 |
| Clock, zone, daylight | built | **worked**: 10 Dec: right to the second against the computer (radio-check-6) | computer, listening only | 2 |
| Supply voltage shown | built | **worked in part**: 15 and 16 Dec: about 13.2 V; not against a meter | hands, nothing sent | 2 |
| Hand microphone keys | built | **never tried**: no record found; its PTT is a line of its own | hands, nothing sent | 2 |
| USB keyboard | built | **never tried**: manual chapter 3 says none has been tried | hands, nothing sent | 2 |
| USB encoder wheel | part of it | **never tried**: whether ours reads one is not known; no record found | hands, nothing sent | 3 |
| Call sign at start-up (stock ABOUT) | not there | not there to try: planned for 1.1 (decided 29 Dec) | - | 3 |
| Start-up, restart, power key off and on | built | **worked in part**: many restarts by the computer; POWER off and on by hand clears a fault (known issue 26) | hands, nothing sent | 1 |
| Settings and channels kept | built | **worked**: 24 Dec, test.14: 209 settings and 35 channels over two restarts; 26 Dec, test.16: 215 and 177. After POWER off by hand: no record found | hands, nothing sent | 1 |
| Fan by temperature | built | **never tried**: no record found of it switching; a noisy start-up fan was mended 5 Dec | hands at the radio | 2 |

## Channels

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| Channel mode, picking a channel | built | **worked**: 10 Dec by CAT 0x42 (radio-check-5); 22 Dec: channels came back in their modes | hands, nothing sent | 1 |
| Store, name and clear on the radio itself | built | **never tried**: channel writes over the link passed 22 Dec; by hand: no record found | hands, nothing sent | 2 |
| All 1,000 read and written over the link | built | **worked**: 10 Dec (radio-check-5, -6) | computer, listening only | 2 |
| Import the stock's channels | built | **worked**: 10 Dec: 34 (radio-check-5) | computer, listening only | 2 |
| Channel lists by region | built | **worked in part**: 25 Dec: 177 channels loaded and kept; none listened to | computer, listening only | 3 |
| TX off for a channel | built | **never tried**: test.13 and .14 notes | short key-up | 3 |

## Transmit

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| FM carrier on 160 to 10 m | built | **worked**: 16 Dec, outside meter, every band (power-run-16dec); 23 to 24 Dec, 14 key-ups by the computer | short key-up | 1 |
| Voice by the microphone in SSB | built | **ran, not checked**: 16 Dec: a whistle in USB gave about 20 W on an outside meter; nobody has listened to a voice | hands at the radio, a second receiver | 1 |
| The right sideband goes out | built | **never tried**: known issue 6: not checked on a receiver | short key-up, a second receiver | 1 |
| Voice by the microphone in FM | built | **never tried**: no record found of speech listened to | hands at the radio, a second receiver | 1 |
| AM | built | **worked in part**: 25 Dec, @aramder, bench: 4.4 W carrier on 20 m, about 91 % modulation; no voice heard | hands at the radio | 2 |
| Mic PTT | built | **worked**: 16 Dec: keyed 5.9 s and let go (row 4) | hands at the radio | 1 |
| Front panel PTT key | built | **never tried**: test.13 notes: never | hands at the radio | 1 |
| CW with a straight key | built | **worked**: 16 Dec: about 23 W, outside meter; CW on every HF band that day | hands at the radio | 1 |
| CW with paddles: dots, dashes, speed | built | **ran, not checked**: 16 Dec: keyed with the keyer on iambic B; dots, dashes and speed not checked | hands at the radio | 1 |
| Sidetone, break-in, delay | built | **never tried**: no record found | hands at the radio | 2 |
| CW text sent by the radio | built | **worked**: 24 Dec: right length on 40 and 10 m at the lowest step; nobody read it | short key-up | 3 |
| CW practice | built | **never tried**: no record found | hands, nothing sent | 3 |
| Power steps | built | **worked in part**: 16 Dec, five bands against an outside meter (power-steps-16dec): uneven, little under step 6 (known issue 2) | short key-up | 1 |
| Power in watts | built | **worked in part**: 25 Dec: 5.0 W set, 3.35 and 3.45 W by the radio's own meter on 160 and 80 m | short key-up, a wattmeter | 2 |
| Power and SWR shown | built | **worked in part**: power within about 6 % on one radio; SWR reads 1.3 to 2.6 into a good load (known issues 1, 5) | short key-up, a wattmeter | 1 |
| 10 m and 6 m | part of it | **worked in part**: 10 m on both radios; 6 m CW on @aramder's bench; off by default for stray signals (#411) | dummy load or another antenna | 2 |
| 4 m | part of it | **never tried**: no record found | dummy load or another antenna | 3 |
| 2 m and 70 cm transmit | part of it | **worked in part**: bench image only: 70 cm FM rows passed 28 Dec on @aramder's radio (vu-rows-29dec); switched off in every release | dummy load or another antenna (bench) | 1 |
| Split and XIT: sends on the other frequency | built | **never tried**: no record found | short key-up, a second receiver | 2 |
| Repeater: CTCSS sent, tone burst, offset | built | **never tried**: the panel sets the tone (radio-check-2); no record found on the air | dummy load or another antenna | 2 |
| DCS | part of it | **never tried**: no record found. Whether a channel keeps one: the records disagree (radio-check-6, coverage). The stock's menu has none | dummy load or another antenna | 3 |
| VOX | built | **never tried**: test.13 and .14 notes: never | short key-up | 2 |
| Compressor, mic gain, TX bass and treble | built | **ran, not checked**: compressor set and read back by CAT 10 Dec; effect not heard | hands at the radio | 2 |
| The radio's own tuner | built | **ran, not checked**: 23 Dec, @aramder: the long search ran and the relays moved, into a load; no antenna matched | hands at the radio | 2 |
| Auto tune on SWR, saved matches | built | **never tried**: test.13 and .14 notes: never | hands at the radio | 2 |
| Carrier for an outside tuner | built | **worked**: 24 and 25 Dec on 40, 20 and 17 m: the tuner matched during it | short key-up | 3 |
| SWR sweep | built | **failed**: 29 Dec, first run: flat curves, the frequency very likely stayed put. Being mended | short key-up | 2 |
| PTT output on the ACC socket | probably | **never tried**: the stock drives no pin of its own for it, and ours drives every pin the stock moves on transmit (`stock-cmp-a.md`). A meter on the socket settles it | dummy load or another antenna | 2 |

## Protections

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| SWR trip | built | **worked**: 16 Dec on 60 and 12 m; 24 Dec on 40 and 20 m | short key-up | 1 |
| TX timer | built | **worked**: 16 Dec: 39.8 s; 23 Dec: 40.1 s, both set to 40 | short key-up | 1 |
| Watt limit | built | **worked**: 20 Dec, @aramder, set at 21 W: tripped on 40 and 12 m (#15) | dummy load or another antenna | 1 |
| PA temperature trip and step-down | built | **never tried**: no record found of either acting | hands at the radio | 1 |
| Low and high supply cut-off | built | **never tried**: no record found of either acting. By 20 Dec, @aramder: a supply cut while sending did no harm | dummy load or another antenna, a bench supply | 1 |
| TX lock | built | **worked**: 23 and 24 Dec: link, CAT and Hamlib each refused; by the mic: no record found | computer, listening only | 1 |
| TX range and region | built | **worked in part**: 24 Dec: 28.4 MHz refused with 10 m off, 60 m refused by the region's table | computer, listening only | 2 |
| Link, port or program gone while sending | built | **worked**: 23 Dec: off after 0.1 s; after 1 s with no message | short key-up | 1 |
| Unknown board: receive only | built | **worked**: 24 Dec: 9 of 9 asks by CAT, FT-817 CAT and link refused. By hand controls: no record found | hands at the radio | 1 |

## Digital modes

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| FT8 receive | built | **worked**: 25 to 29 Dec: 6,995 messages in 18 runs, 6,222 also read by the computer (rota) | computer, listening only | 1 |
| FT4 receive | built | **worked**: 25 to 29 Dec: 1,335 matched (rota) | computer, listening only | 2 |
| JS8 receive | built | **worked**: 25 to 28 Dec: 70 matched (rota) | computer, listening only | 3 |
| WSPR receive | built | **worked**: 25 to 29 Dec: 220 matched (rota) | computer, listening only | 3 |
| CW decoder | built | **worked**: 25 to 29 Dec: 313 words matched (rota) | computer, listening only | 2 |
| RTTY receive | built | **ran, not checked**: 101 runs: 239 words, none matched the computer's (rota) | computer, listening only | 2 |
| PSK31 receive | built | **worked**: 25 to 27 Dec: 23 words matched (rota) | computer, listening only | 2 |
| Olivia, Contestia receive | built | **worked in part**: 27 Dec: a little on 8/250; other pairs not (rota) | computer, listening only | 3 |
| Hellschreiber receive | built | **never tried**: manual chapter 7: not yet shown | computer, listening only | 3 |
| NavTex receive | built | **worked**: 25 to 29 Dec: 108 matched (rota) | computer, listening only | 3 |
| DSC receive | built | **worked in part**: 27 Dec: one call on HF with a right check character; VHF never | computer, listening only | 3 |
| WeFax receive | built | **worked**: 25 to 28 Dec: pictures (rota) | computer, listening only | 3 |
| SSTV receive | built | **worked in part**: by 29 Dec: Scottie 1; other kinds not (manual chapter 7) | computer, listening only | 3 |
| APRS and packet receive | built | **ran, not checked**: 5 runs, 0 packets; whether one was on the air is not known | computer, listening only, with a 2 m antenna | 3 |
| FT8 send | built | **ran, not checked**: 25 Dec, @aramder: 13 s at 2.5 W, ended by itself; no station recorded reading it | short key-up | 2 |
| FT4, JS8, WSPR, Olivia, Hell, SSTV send | built | **never tried**: manual chapter 5: not tried | short key-up | 3 |
| RTTY and PSK31 send | built | **never tried**: test.13 notes: never from A-CALL; no record found of another way | short key-up | 2 |
| Packet send | built | **ran, not checked**: 25 Dec, @aramder: tones on the air; decoded by nobody | dummy load or another antenna | 3 |
| A-CALL, stored messages on keys 1 to 4 | built | **never tried**: no record found | short key-up | 2 |
| KISS TNC, APRS beacon | built | **never tried**: no record found | short key-up | 3 |
| Voice keyer | part of it | **never tried**: it can't send yet; recording: no record found | hands, nothing sent | 3 |
| DMR | not there | not there to try: later: roadmap item 71, deferred-features | - | 2 |

## Computer, phone and network

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| CAT, the stock's own commands | built | **worked**: 10, 23 and 24 Dec (radio-check-3, test.13 notes) | computer, listening only | 2 |
| Hamlib | built | **worked**: 11 Dec (radio-check-12); 21 to 24 Dec, key-ups too | computer, listening only | 2 |
| FT-817 commands | built | **ran, not checked**: 24 Dec: frequency read and its PTT refused; a program using it: no record found | computer, listening only | 2 |
| Receive sound to the computer over USB | built | **worked**: 25 to 29 Dec: the computer's decoders read it (rota) | computer, listening only | 2 |
| Sound from the computer sent over USB | built | **worked**: 20 Dec, @aramder: a tone in USB, 11.5 to 19.1 W on nine bands | dummy load or another antenna | 2 |
| WSJT-X, fldigi or JS8Call, sending | built | **never tried**: no record found | short key-up | 2 |
| I/Q sound for SDR programs | built | **never tried**: no record found; the panel row moves | computer, listening only | 3 |
| RS232 port | built | **never tried**: manual chapter 11: not yet seen | hands at the radio | 2 |
| Bluetooth: control | built | **never tried**: no record found | hands, a phone | 2 |
| Bluetooth: music (MUSIC tile) | built | **never tried**: no record found | hands, a phone | 2 |
| Bluetooth: FT8 from a phone | not there | not there to try: comes with our own app on Android, after 1.0 (decided 29 Dec) | - | 2 |
| Network socket, remote through the maker's site | not there | not there to try: later: release-1-roadmap leaves the LAN out of the first beta | - | 2 |
| App: connect, control, settings | built | **worked**: 6 Dec, by the owner on Linux; the link under it used by scripts since 10 Dec | computer, listening only | 1 |
| App: other pages (channels, log, spots, pictures, new layout) | built | **never tried**: manual chapter 10: no radio test on record | hands, nothing sent | 3 |
| App on Windows | built | **worked in part**: 16 Dec, @aramder: installs, connects, follows (#82) | hands at the radio | 3 |
| Listening and tuning from away | part of it | **never tried**: 29 Dec: tried with a pretend radio only | hands, nothing sent | 3 |

## Install, update and going back

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| Update over the cable | built | **worked**: 6 Dec from the app; 24 to 28 Dec many times by command | computer, listening only | 1 |
| Install by stick | built | **worked**: 7 Dec, an earlier build. A first install over stock since test.10: no record found | hands at the radio | 1 |
| Back to stock by stick | built | **worked**: 7 Dec: the same bytes as the backup | hands at the radio | 1 |
| Back to stock from the app | built | **never tried**: known issue 24 | hands at the radio | 2 |
| A stick after a cut update | built | **never tried**: no record found | hands at the radio | 1 |
| Rescue over USB from a crash loop | built | **worked**: 23 Dec: four crash images replaced (local run radio-rescue-1) | computer, listening only | 1 |
| Calibration taken from the stock's chip | built | **worked**: 10 Dec and later installs (radio-check-2 on); the values not checked by instruments | computer, listening only | 1 |
| Calibration editing | left out on purpose | not there to try: read only: deferred-features, settings-app question 2 | - | 3 |

## Position and hopping

| Function | Ours | Shown on a radio | Who can try it | Matters |
|---|---|---|---|---|
| GPS fix and time | built | **worked**: 10 Dec: 9 satellites, clocked FT8; 22 Dec: 6. The GPS screen: no record found | hands, nothing sent | 2 |
| Compass | built | **ran, not checked**: 11 Dec: the sensor answers; no reading taken (radio-check-15) | hands, nothing sent | 3 |
| GPS data passed to the computer (stock GPS_TRANS) | not there | not there to try: planned for 1.1 (decided 29 Dec) | - | 3 |
| Satellite passes and Doppler | built | **never tried**: no record found | computer, listening only | 3 |
| Frequency hopping | built | **ran, not checked**: 10 Dec: starts and stops with a made-up key (radio-check-5); never between two radios | two radios | 2 |
| Encryption | built | **never tried**: a made-up key stored and cleared 10 Dec; nothing sealed or opened on a radio. The stock only stores the setting | two radios | 3 |
| Doppler, LoRa, ALE, Q-CHAT, MESSAGE | left out on purpose | not there to try: not in the V3.7.2 image: roadmap item 44 | - | 3 |
