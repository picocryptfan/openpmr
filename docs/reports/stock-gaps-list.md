# stock-gaps-list: everything the stock has, against ours, from the user's side

Job `stock-cmp-rest`, 30 Dec 2026 (UTC), on master `d9820dde5`. Reading only: no radio, no build, no code changed. The stock is V3.7.2 (the SWD backup), with V3.7.6 and V3.7.7 where they add or drop something. Our own words, no copied code.

How the list was made whole: every window the stock's code opens, every entry of its main key table (short and long), every label of its pages, its app icons and its CAT cases were read from the image and set against our code. Labels were compared between the three versions too. "Shown on a radio" comes from `docs/reports/function-record.md` (29 Dec 2026), not from finding a name in our code. What was not reached is at the end.

Kinds: **M** missing, **N** in ours but not shown on a radio, **D** differs on purpose, **S** in ours and shown. Sizes: small (hours), a day, more.

## Missing, in the order a user would miss them

| # | What the stock does | Ours today | Size | Waits for |
|---|---|---|---|---|
| M1 | Transmits on 2 m and 70 cm | closed; 70 cm FM and 2 m by a bench image only | more | the bench rows on @aramder's radio, then a TX review |
| M2 | Switches itself off after 60 s of low supply (Low Power Shutdown) | the row acts now: off after 60 s under the voltage set, off to start as the stock's | done | in since 30 Dec 2026; not tried on a radio yet |
| M3 | Phone FT8 over Bluetooth sound (the radio as a headset) | control and music only | more | our Android app, after 1.0 (decided 29 Dec) |
| M4 | Network socket: control over TCP, sound over UDP, the NETWORK page | nothing on the socket | more | later (`docs/release-1-roadmap.md`) |
| M5 | DMR, and analog FM through the same module (DFM) | groundwork, closed | more | roadmap item 71, a module |
| M6 | EX_SQL: squelch in every mode | "Squelch, not FM" (id 534), off to start: over the band's own noise, not a fixed S-meter level | done | in since 30 Dec 2026 and seen on a radio that day by the speaker's own gain: open at 0, shut on the band's noise at 12 in USB, LSB, CW, AM and digital; at 6 it shut in USB and AM and stayed open in LSB, CW and digital. The computer hears it all, as its help says |
| M7 | User setup page behind a code: correct the frequency, voltage and S-meter calibration | four rows in System, no code, 0 is the factory's: receive and transmit frequency, supply, S-meter (ids 535-538) | done | in since 30 Dec 2026; not tried on a radio yet |
| M8 | Key `7` held: tunes onto the carrier in the passband (UHSDR's snap) | key `7` held does it | done | in since 30 Dec 2026; not tried on a radio yet |
| M9 | KEY MODE's fourth choice, BUG: automatic dots, dashes by hand. Only the name: no code in V3.7.2, V3.7.6 or V3.7.7 can select it | Keyer mode "bug" does it | done | in since 30 Dec 2026; not keyed on a radio yet |
| M10 | A USB mouse, or a wheel that reports as one, tunes the radio | a mouse is recognised, but nothing reads its movement | small | whether the maker's wheel reports as a mouse is not known: try one |
| M11 | Hopping through the stored channels, in order | a band range by a keyed pattern; sets from channels refused | done | in since 30 Dec 2026: four channels on 20 m hopped in order at the rate set, each on its own frequency, and 40 m as before after it; one hop in 24 was skipped. Sending while hopping is refused |
| M12 | CAT 0x33: USB sound or I/Q chosen by the computer | the computer's choice is followed | done | in since 30 Dec 2026; not tried on a radio yet |
| M13 | CAT 0x0C: sleep, and the same command wakes | sleep, and the same command or a key wakes | done | in since 30 Dec 2026; not tried on a radio yet |
| M14 | CAT 0x1D numbers 14 to 16: 4 m (region 2 list), 2200 m, 630 m | 14, 15 and 16 as the stock's | done | in since 30 Dec 2026; not tried on a radio yet |
| M15 | L-Time: length of the lead-in tone, 50 to 300 | "Tone burst length", 500 to 3000 ms (the stock's 50 to 300), 1 s to start | done | in since 30 Dec 2026; not tried on a radio yet |
| M16 | A recalled channel can bring back the settings stored with it (squelch, gains), and the VFO is kept aside: the Factory Reset switch | channels keep their own fields; no such switch | done | in since 30 Dec 2026: volume and RF gain came with the channel both ways, a mute stayed, and the VFO's own came back |
| M17 | GPS_TRANS: GPS sentences passed on to the computer | "GPS to computer" | done | in since 30 Dec 2026; not tried on a radio yet |
| M18 | Call sign shown at start-up | the call sign shows at start-up | done | in since 30 Dec 2026; not tried on a radio yet |
| M19 | CAT 0x02 to 0x05: open, tune and read the broadcast radio | open, tune and read, as the stock | done | in since 30 Dec 2026; not tried on a radio yet |
| M20 | Air pressure on the DIR page, with the 9-axis module | heading, pitch and roll only | small | whether our sensor board carries a barometer is not known |
| M21 | Date of the first transmit enable, on ABOUT | "First transmission" in About | done | in since 30 Dec 2026; not tried on a radio yet |
| M22 | Keys `3` and `5` held: short checksummed bursts in RTTY on a timer, one role each, until the same key stops them; `4` and `6` go with them | none | small | the owner: what it is for is not known, and it keys TX |
| M23 | APRS position reports over a cellular module | APRS on the air instead | more | nothing: the maker took it out in V3.7.6 |

Not a page or a key: the unit's own I/Q trim at each transmit frequency and the tuner search's start pattern are in since 30 Dec 2026 too, both seen on a radio on 30 Dec 2026; the wait at key-up is still longer in ours.

## In ours, not shown on a radio

| # | The stock's | Ours, and what is on record |
|---|---|---|
| N1 | VSWR scan page | failed on 29 Dec (flat curves); mended on master, no run since |
| N2 | Internal tuner: TUNE short and long, tuning by itself over VSWR-TUNER | It tunes an antenna: with the stock's search it matched on 20 m and said "Good without tuner" on 17 m; on 80 m the longer search matched where the stock's way stopped short; on 40 m the set it kept was better than none and still over the limit (30 Dec 2026). Tuning by itself over VSWR-TUNER: not shown |
| N3 | Voice in SSB, on the right sideband | about 20 W from a whistle; sideband never checked on a receiver |
| N4 | Voice in FM and AM | FM never listened to; AM measured on a bench, no voice |
| N5 | MIC gain, CMP, transmit BAS and TRB | set and read back; effect never heard |
| N6 | Receive on 2 m and 70 cm by ear, the air band, 4 m, 6 m | levels only, or never tried |
| N7 | NR, NB and PEAK, their levels, and DSP held | Heard over USB, 30 Dec 2026: NR takes 12.8 dB off noise at strength 160, and 21.5 dB more at 200 than at 1; it takes a steady carrier down too, 25.8 dB. NB leaves steady noise alone at level 5 and adds 3 dB at 15; not tried on real pulses. The app's NR, NB and manual notch work and show in the radio's state; the notch at 1000 Hz sits at 1002 Hz, 18 dB deep. PEAK and DSP held: not shown |
| N8 | AGC I to V and OFF, IF gain | Heard over USB, 30 Dec 2026: IF gain 1.00 dB a step; the AGC holds the sound within 6.2 dB for 56 dB at the input; OFF holds the gain; IV recovers in 178 ms for 250 set. I, II and III recover faster than set (2.5 s for 4, 0.94 for 2, 0.25 for 0.5), and I and II take 0.7 and 0.4 s to settle after a rise. V: not told |
| N9 | Receive BAS and TRB | Heard over USB, 30 Dec 2026: at -20, -10, +10 and +20 dB both follow their curves within 2.5 dB |
| N10 | T-CTSS, R-CTSS, L-Voice | never tried on the air |
| N11 | Split and XIT while sending | never tried |
| N12 | Paddles (AUTO-L, AUTO-R), KEY SPEED | keyed; dots and speed not checked with a paddle. CW text sent by CAT was on the air 3.92 s where its speed gives 3.74 s (30 Dec 2026) |
| N13 | STF and STG sidetone, TX-RX delay | never tried |
| N14 | TRAINING (practice, no transmit) | never tried |
| N15 | A-CALL: texts, COUNT, DELAY, keys 1 to 4 held | never tried |
| N16 | RTTY decoder | ran 101 times, no word matched the computer's |
| N17 | RTTY sent from a USB keyboard, its F keys and ALT+F keys | never tried |
| N18 | Front PTT key | never tried |
| N19 | Hand microphone's keys | never tried |
| N20 | Headphones, headset socket, HVOL | never tried |
| N21 | KEY-VOLUME (key click) | never tried |
| N22 | KEY-LED, LED_BRIGHTNESS, BACKLIGHT, AUTO-SLEEP | never tried |
| N23 | FAN-EN-TEMP, FAN-AUTO | never tried |
| N24 | DBM_EN, and the S-meter against a known signal | never tried |
| N25 | Refusals for heat, low and high supply | never seen to act |
| N26 | VOX_EN, VOX_THRESHOLD | never tried |
| N27 | Speaker silent while sending, but in CW and digital | built; no record found |
| N28 | AF, RF, DSP, spectrum, PA and CW pages worked by hand | never tried by hand |
| N29 | Storing and naming a channel on the radio | never tried by hand |
| N30 | Bluetooth: CAT for a phone program, the MUSIC page, the microphone's PTT | never tried |
| N31 | RS232 as a CAT port | never tried |
| N32 | PTT output on the ACC socket | never tried |
| N33 | I/Q sound to an SDR program; PTT by RTS | never tried |
| N34 | WSJT-X and the like, sending | never tried with the program |
| N35 | FT-817 commands, for programs that know them | a frequency read; no program used |
| N36 | DIR: GPS page and compass | the fix works; the page and a heading not seen |
| N37 | Hopping on and off, rate, GPS sync | starts, stops and hops in order over a range and over stored channels, by the receiver's own frequency (30 Dec 2026); never between two radios |
| N38 | RADIO: broadcast FM | tunes by its level; not listened to. The computer does not hear it over USB, by design (30 Dec 2026) |
| N39 | OUT-BAND-EN (ours: Band pull, the other way round) | no record found |
| N40 | Mic/Line Select (V3.7.7) | our microphone source row; no record found |

## Differs on purpose

| # | The stock's | Ours | Whose decision, when |
|---|---|---|---|
| D1 | BAND held: CW settings | channel mode; CW settings under MODE | the owner, 2 Dec (`docs/keys-plan.md`) |
| D2 | AF held: channel mode | mute | the owner, 2 Dec |
| D3 | MODE held: other sideband, NFM or WFM | the mode's own settings; both sidebands in the MODE list | job `keys-plan`, 2 Dec |
| D4 | PA held: 5 W or 20 W range | TX lock; power is one scale, steps 1 to 30 | keys: 2 Dec; steps: `development/hidden-settings.md`, 9 Dec |
| D5 | MENU held: the apps; pressed: confirm | pressed: the apps; held: the key list | the owner, 21 Dec |
| D6 | `.` held: 5 W carrier | on TUNE held, with "Outside tuner" set | manual chapter 3; date not looked up |
| D7 | Left, right held: pick a channel to store | scan down or up (the stock has no scan) | the owner, 2 Dec |
| D8 | TX-EN, off from the factory | TX lock, the other way round, off | the owner, 27 Nov |
| D9 | VSWR-THRESHOLD can be off; power cut, radio stays keyed | 2 to 10, never off; unkeys | the owner, 8 Dec |
| D10 | TOT-TIMER acts at full power only | at every power | `docs/stock-firmware.md` § 3 |
| D11 | CWR and CWL | one CW mode | the owner, 16 Dec |
| D12 | Decoder THRESHOLD | set by itself; row hidden | job `decoders-own`, 14 Dec |
| D13 | POWER held about 1 s | 3 s, as the maker's manual says | `power_key.h` |
| D14 | HFSS "Encryption", own and target id: shown, nothing reads them | real encryption, ids in use | kept and improved: the owner, 27 Nov |
| D15 | Region AIR over CAT 0x54 | refused | comment at `glue_region` |
| D16 | CAT 0x43, 0x45, 0x50, 0x51, 0x65 (module fields, factory and test commands) | echo, or nothing | `cat-unknown.md`, `cat-0x45-rxlo.md` |
| D17 | CAT calibration sets are saved | until power-off only | `docs/protocol.md` |
| D18 | Icons that open nothing: MESSAGE; QCHAT from V3.7.6 | not in our grid | roadmap item 44 |
| D19 | 4 m transmit | shown in region 1; "Filters" and "Regional" don't send there | the TX range's three choices: the owner, 30 Nov |
| D20 | Factory and agent setup pages: per-band trims, relays stepped by hand, keys `8` and `9` held | none; values imported, read only | held as risky, `development/hidden-settings.md` § 1 |

## In ours and shown on a radio

S1 tuning, steps and typed frequency. S2 band list, each band keeping its dial and mode. S3 A/B and A=B. S4 split. S5 RIT, in part. S6 filter widths, in part. S7 RFG and AMP, in part. S8 FM squelch. S9 NFM and WFM, in part. S10 spectrum and waterfall, span and layouts. S11 speaker volume. S12 HOUR, MINUTE, SECOND and GPS time. S13 supply voltage. S14 channel mode, 1,000 channels, import. S15 FM and CW carrier, 160 to 10 m. S16 the microphone's PTT. S17 straight key. S18 power setting and meter, in part. S19 VSWR trip. S20 TOT-TIMER. S21 HAM_AERA region, in part. S22 the stock's CAT over USB. S23 USB sound both ways. S24 GPS fix. S25 POWER off and on, in part, and the settings kept. S26 update by stick, and back to the stock.

## What reports C and D had left, now read

- Knob: the stock's reader (`0x0805e8f0`) is UHSDR's, as ours. It holds no speed-up; the routine that turns counts into hertz was not read. Clock chip: its set-up (`0x0806df6c`) is the usual one, with no step that ours lacks seen.
- Digit keys held, open since `hold-trace.md`: 1 and 2 send A-CALL's first and second text (`0x080540a8`, `0x0805408c`). 3 and 5 do key TX: their steps (`0x0803b6bc` for 3, `0x0803b268` for 5) call the PTT key's own routine (`0x08094308`) in RTTY and send a four or five byte frame that ends in its sum (high for the code; which two radios would use it, and for what, is not known). 7 is the snap (`0x0804aba4` sets the flag, the spectrum code averages 10 passes). 8 and 9 act only with a setup level open.
- Relays stepped by hand (`0x0805d3b0`): called only from the setup page (`0x08057038`).
- App icons, by the switch at `0x080592c0`: MESSAGE opens nothing. In V3.7.6 and V3.7.7 QCHAT sits where APRS was and opens nothing either; both versions no longer have the APRS page.
- A Bluetooth window with a search button is in the image and on no icon; whether anything reaches it is not known.
- CAT 0x0E, 0x11, 0x12, 0x14, 0x15, 0x16 and 0x20: ranges and offsets the same as the dispatcher's in report D.
- Labels new since V3.7.2: QCHAT, DHCP, Mic/Line Select. Nothing else a user would see.

## Not known, not reached

- Key click length and pitch; the meters' drawing; the CW page's CAT ranges; the FT-817 commands one by one; the default values; whether the stock's transmit check reads its band lists; how it clamps a channel written over CAT; its USB descriptors against ours.
- UHSDR's own menu labels (AGC slopes, colours and others) are in the image. Which of them a user can reach, beyond the setup pages, is not known.
- V3.7.6 and V3.7.7 beyond their labels and icons: only what the `stock-376` and `stock-377` reports say.

## Docs this makes out of date (not changed here)

- `docs/manual/11-sockets-power-battery.md`: lists an encoder wheel for the USB-A socket (M10).
- `docs/stock-firmware.md` § 1: the digit keys' holds; § 3: KEY MODE's BUG.
- `docs/reports/function-record.md`: Q-CHAT is an icon from V3.7.6.
