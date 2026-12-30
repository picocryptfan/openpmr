# Nexus: what we can learn from it, write ourselves or copy (29 Dec 2026)

[Nexus](https://github.com/kd9taw/Nexus) by @kd9taw is an amateur radio station program for Windows, macOS, Linux and Raspberry Pi: digital modes, CW, voice, logbook, awards, maps. It is GPLv3 as we are, in Rust and Tauri as our app. Read at commit `923bf37c9` (29 Dec 2026); nothing of it was built or run, so every figure of theirs below is quoted, not measured by us.

What it does especially well: it names the source and licence of every borrowed part in one file (`NOTICE`, 135 KB), it says on screen why something isn't working, and it marks which figures are from the bench and which are from the air.

**Two things to act on first**
- **FT2's cycle.** Our open FT2 branch (#5) counts 3.8 s cycles, taken from POTACAT. Nexus uses 3.75 s (`crates/ft2/src/lib.rs`:6), and so does Decodium 3's own source, whose FT2 it is (`widgets/mainwindow.cpp`:14359 and 15642 at `55aee72f`). Settle it before #5 merges.
- **The CW model's licence.** Nexus's CW decoder uses the DeepCW model, listed in its `NOTICE` as AGPL-3.0. Its author changed the model's repository to MIT on 26 Oct 2026, two days after a second version that adds a much smaller model. The author is the only committer there.

## 1. What Nexus has that we don't
Lines are of source, tests in the same file included. "Port" is their code rewritten for our side; "own" is ours from the idea or the specification. Size is the job here.

| Feature | Where for us | Worth | Way | Theirs | Touches here | Size |
|---|---|---|---|---|---|---|
| FT2 as Decodium sends it, 3.75 s cycle | radio, app | high: a held feature that must meet others on the air | own, checked against theirs | `crates/ft2` 453; `libtempo/vendor/wsjtx/lib/ft2` 1,798 | `firmware/ft2`, `fx_engine.c` on #5 | small |
| APRS chip that says what is wrong: monitor off, wrong frequency, wrong mode, no input, failed checksums, silent, listening | app, then radio | high: an empty APRS list explains itself | own | `docs/guide/aprs.md`:65-88; `ui/src/aprsHealth.test.ts` 587; `AprsCockpit.tsx` 2,177 | `web/decoders-ui.js`, `firmware/aprsapp` | small |
| CW read by a neural network, over 400 to 1200 Hz at once | app | high: weak and off-pitch CW | copy the model, port the code round it | `crates/deepcw` 648 (model not in their tree) | `app/`, `web/cw-ui.js` | middle |
| APRS decoder tests with what a receiver does to the sound: de-emphasis, uneven tones, clock error, noise, a packet inside a live channel | tests | high: our APRS isn't shown on the air yet | port | `crates/tempo-core/tests/aprs_offair.rs` 375 | `firmware/test` | small |
| JS8 fifth speed (JS8 60) | radio, app | low: heard only by JS8Call 3.0 and later | own: our decoder for it is written, not joined in | `crates/js8/src/phy` | `firmware/js8` | small |
| JS8 store and forward (a message held until its station asks), relays, stations heard only through a relay | app, radio | middle: reaching a station you can't hear | own from JS8Call's rules, theirs as the check | `crates/js8/src/proto` (`station.rs` 8,139 with tests) | `js8_station.c`, `web/js8-ui.js` | middle |
| JS8Call's own API, read-only, for other programs | app | low to middle | own | `docs/guide/js8.md`:401 | `app/link` | small |
| Waterfall with a kept history: pause, look back, change colours or zoom on what has passed | app | middle: "what was that?" | port | `ui/src/waterfallHistory.ts` 221 | `web/fall.js` | small |
| Waterfall in 3-D | app | low | port | `ui/src/dss.ts` 176, `ui/src/spectrum/dss.ts` 399 | `web/fall.js` | small |
| MSK144 | app | middle, once V/UHF sideband works | copy WSJT-X's | `crates/msk144` 810 | `app/` | middle |
| Q65, JT65 | app | middle for 6 m, low else | copy WSJT-X's | `crates/q65` 565, `crates/jt65` 518 | `app/` | middle |
| FST4, FST4W | app | middle: 2200 and 630 m beacons | copy WSJT-X's | `crates/fst4` 599 | `app/` | middle |
| JTTY, typing on the waterfall | app | low | copy WSJT-X's | `crates/jtty` 1,999 | `app/` | middle |
| SSTV in 18 formats received, 15 sent; we have 4 | app, then radio | middle | port | `crates/tempo-sstv` 13,289 | `firmware/sstv`, `web/sstv.js` | small a format |
| QPSK31, PSK63 | app, radio | low to middle | PSK63 own (in our code, no control yet); QPSK port | `crates/tempo-core/src/psk` 2,795 | text modes | small |
| "Your turn" cue in a CW contact | app, phone app | middle for new operators | own, from its written rules | `crates/tempo-core/src/cw_turn.rs` 1,407 | `web/cw-ui.js` | middle, needs a good decoder |
| Country, new-one and worked marks from a country file | app | middle: planned (FT8 marks) | copy the data file, own code | `crates/propagation/data/cty.dat`, `dxcc.rs` | `web/ft8-ui.js`, `web/log.js` | small |
| Needed board: who is on the air now that you need, each row with its evidence | Dashboard | high there | own | `crates/propagation/src/needalert.rs` 4,554 | nothing here | large |
| Maps, propagation, band openings, awards, satellites' needs, IOTA, logbook uploads | Dashboard | middle there | own or port, its choice | `crates/propagation` 77,168 | nothing here | large |
| Contest and Field Day modes, Cabrillo | app (part there: `web/contest.js`), Dashboard | middle | own | `crates/tempo-core/src/contest`, `fieldday.rs` | not compared | not known |
| Winlink mail | app | middle: planned after 1.0 | port, with two other authors' parts in it | `crates/tempo-core/src/winlink` 14,330 | new | large |
| Voice keyer and recording of contacts | app | middle | own | `docs/guide/phone.md` | sound path, transmit review | middle |
| Tempo's own chat modes | nowhere | only Nexus stations hear them | - | `crates/tempo-fast` | - | - |
| License-class transmit lock, remote by an account, Hell, FreeDV on the radio | nowhere | decided otherwise here | - | - | - | - |

**Where both have it**
- **FT8 and FT4:** Nexus decodes with WSJT-X's own code and JTDX's. Ours reads steady FT8 1.4 dB weaker than WSJT-X 3's standard decoder and slowly fading FT8 1.1 dB weaker, on made-up signals (`docs/reports/ft8-better.md`). Ours wasn't compared with the JTDX-style one. Nothing to copy; their bench is a good yardstick.
- **JS8:** theirs is within 0.1 dB of JS8Call 3.0.3 at 50 % and 0.4 to 0.9 dB behind JS8Call 2's (`crates/js8/tests/decode_parity.rs`:35-39). Ours is about 1 dB ahead of JS8Call at Slow (`docs/reports/js8-slow.md`). Keep ours.
- **RTTY:** theirs is fldigi's receive path, plus a confidence for each letter. Ours is our own, and hasn't been shown on the air. The two weren't compared: worth doing (section 3, item 4).
- **PSK31:** the same design in both (matched filter, 16 phases against our 8, frequency following of ±25 Hz against our ±50). No figure of theirs found.
- **Sharing the radio:** both speak Hamlib's NET protocol on port 4532. Theirs answers several commands on one line and logs each refusal with its reason; ours sets the power and the tuner, which theirs doesn't serve. The refusal log is worth having.
- **APRS Mic-E:** both apps read it. Our radio's own screen shows such a station with no position: a small job from our own `web/decoders.js`.

## 2. Whose code, and the credit we'd write
File header of anything taken: `Ported from Nexus (https://github.com/kd9taw/Nexus, commit 923bf37c9, <path>), Copyright (C) 2026 KD9TAW, GPL-3.0-only`, then the original author's line below, then our changes. Changelog: "from Nexus by @kd9taw (GPLv3)". Their GPL is version 3 only, so a file of ours with their code in it is version 3 only too.

| Taken | Whose | Licence | Credit to add |
|---|---|---|---|
| `aprs_offair.rs` | Nexus | GPL-3.0-only | the header above |
| `waterfallHistory.ts`, `dss.ts` | Nexus, after AetherSDR (`WaterfallHistoryBuffer`, `DssRenderer.cpp`) | GPLv3 both | "after AetherSDR, https://github.com/aethersdr/AetherSDR, GPLv3" |
| `crates/deepcw/src/lib.rs` (sound to spectrum, letters out) | Nexus | GPL-3.0-only | the header above |
| DeepCW model | e04, https://github.com/e04/deepcw-engine | MIT since 26 Oct 2026 (`79104fbe`), AGPL-3.0 before | "Copyright (c) 2026 e04, MIT", its text shipped with the model |
| `rtty/demod.rs` | Nexus, from fldigi: Dave Freese W1HKJ, Stefan Fendt DL1SMF, Tomi Manninen OH2BNS; slicer design by Kok Chen W7AY | fldigi GPL-3.0-or-later | all four named, with fldigi's address |
| `crates/tempo-sstv` receiver | Oona Räisänen OH2EIQ (slowrx, ISC); Jason Herald (slowrx.rs, MIT); PD50, 90, 160, 290 tables and the sender by Nexus | ISC, MIT, GPLv3 | both notices whole, and the header for Nexus's parts |
| MSK144, Q65, FST4, JT65, JTTY (`libtempo/vendor/wsjtx`) | Joe Taylor K1JT and the WSJT Development Group; Q65's codec by Nico Palermo IV3NWV (GPL-3.0-or-later); JT65's Reed-Solomon by Phil Karn KA9Q (GPL, no version named) | GPLv3 | WSJT-X's own copyright notice word for word, as `NOTICE`:28 has it; take these from WSJT-X itself |
| FT2 (`lib/ft2`) | K1JT and the WSJT group, reworked by IU8LMC (Decodium 3) | GPLv3 | both named; needed only if code is taken, not for the 3.75 s fact |
| JS8 recordings (`A_2_9.wav`, `A_3_3.wav`, `E_2_1.wav`) and dictionary | JS8Call's own test files; `jsc_list.cpp` | GPLv3 | "JS8Call, https://github.com/js8call/js8call"; we have the word list already |
| `cty.dat`, `cty.csv` | Jim Reisert AD1C, Big CTY of 15 Jan 2025 | MIT | his notice whole; fetch a fresh one from country-files.com |
| Not to take | IOTA lists (their own permission), ClubLog key, satellite list (CC BY-SA 4.0), US licence data (source not checked) | - | - |

**The CW model's two licences.** Nexus's code accepts only the first version (`lib.rs`:140 asks for `log1p`; the second uses `noise_q90_log1p`), which was under AGPL-3.0 when it came out. GPLv3 section 13 lets an AGPL part be joined to our app; we would ship its licence text and source, and offer the source to anyone using it over a network, which our remote link could come under. The second version, taken from the repository as it stands, asks only for the MIT notice. That is the one to use. How it was trained and on what isn't in the repository.

## 3. The ten best for us, in order
1. **FT2 on the right cycle** (with #5). FT2 stations here would start in step with Decodium's. Today's 3.8 s slips 0.05 s against it at every cycle. Nexus's author writes that those on the air run Decodium (`crates/ft2/src/lib.rs`:7), and Nexus has Decodium 3's decoder to test against. Change the period and the date's phase, then decode files made by Nexus's encoder and the other way round. Decodium also has an "async" way of sending: read it first. Not known: what POTACAT's users hear on the air.
2. **APRS that says what is wrong** (small; after 1.0, or before if there's time, since it helps prove APRS). One line above the station list, the first true cause wins: the decoder is off, not on the APRS channel, not in FM, no sound, packets heard but none whole, squelch closed, listening; with a button that tunes to the right channel. The app knows the mode, frequency and decoder already. The radio would need to count failed packets.
3. **APRS tests with a receiver's faults in them** (now: tests only). Their 13 tests put de-emphasis, uneven tones, clock error and noise on a packet. The same cases on our decoder would tell a decoder fault from an antenna one.
4. **RTTY measured against fldigi's design** (now: tests only). Ours hasn't read a real station yet. Their port gives a second decoder to run on the same recorded sound, on a computer. If ours loses, port the slicer; if not, we stop doubting it.
5. **The neural CW decoder in the app** (after 1.0). Text from CW too weak or too far off pitch for the usual decoder, with no tuning by the user. It is strong because it looks at many seconds of the whole picture at once, before and after each letter, and has learned what letters look like, where the usual kind decides dot by dot against a level. Nexus and the model's page give no sensitivity figure, so the first step is a test: ours and it on the same sound. The large model is 15 MB, the small one 1.2 MB. See below for the radio.
6. **A waterfall that can be rewound** (after 1.0). Pause, slide back some minutes, zoom in on what passed. It keeps the numbers, not the picture: about 2 MB for 2,048 lines, about 4 minutes at 8 lines a second. It fits our plan for instant replay of sound: the two together let you see and hear it again.
7. **MSK144, Q65 and FST4 in the app** (after 1.0; MSK144 and Q65 once V/UHF sideband sends). Copy WSJT-X's sources as `libtempo` does, with a thin Rust layer for each. The cost is a Fortran compiler and FFTW in our build on every system; for one mode a rewrite may be less work. FST4 first: it is used on HF and below, so it doesn't wait for V/UHF.
8. **More SSTV formats** (after 1.0, already in the plan). Scottie 2 and DX, Martin 2, Robot 72, PD50 to 290: line times and tone tables from their `modespec.rs` (under MIT and ISC), our decoder kept.
9. **JS8 relays and messages kept for others, fully** (after 1.0). Our radio acknowledges a message and answers QUERY MSGS with NO, since nothing is held for others yet, and we found no relaying in `js8_station.c`. Nexus's tests of who answers what, and when, are a ready list of cases. Relaying keys the radio by itself, so it stays off until the user turns it on.
10. **Country and "new one" marks from AD1C's file** (with the FT8 marks already planned). One MIT file in place of a table of our own. The needed board itself goes to Dashboard, and its best idea with it: every row says who heard the station, how far from you and when.

**Could the small CW model run on the radio?** Read from the model file's own tables, not tried. It has 199,331 numbers, so about 200 KB at 8 bits each, and hears a 25 Hz slice at 800 Hz, which suits a radio tuned to one signal. Its layers need roughly 106 million multiplications for each look at 10 s of sound, without its first two layers, and as many again for each new look. The processor runs at 400 MHz and has the receiver to run too. The modes study counted about 190 KB of flash free, before FreeDV left. So: the app first; for the radio, only a timing test could tell, with the model kept in the outside flash or trained smaller. Its working memory wasn't worked out.

## 4. Nexus with a PMR-171 today
- **Picking it:** the PMR-171 isn't in its list by name. Typing model number 40001 works by its guide (`docs/guide/settings-reference.md`:471). It is on the list of radios that can't send CW by CAT (`rigmodels.rs`:801), so CW goes out as sound.
- **Hamlib 4.7.1** ships with it (`scripts/fetch-hamlib.sh`:11, `fetch-hamlib-unix.sh`:37). That version lacks the fix for the length of the radio's status answer (`7b71d0d27`, in Hamlib's master since August), without which frequency reads fail on stock 3.7.6 and on OpenPMR (`docs/hamlib.md`). So 40001 isn't expected to follow our dial until it moves to a Hamlib with that fix. That driver also reads no meters, can't set the power, and its split does nothing.
- **What should work now:** model 2, "NET rigctl", at our app's own server (`docs/rigctld.md`), with the radio's USB sound. Both use port 4532; Nexus takes another by itself when it's taken, so start ours first. Not tried.
- **`set_powerstat`** (CAT 0x0C, which switches OpenPMR off today, and only the POWER button brings it back): **we found nothing in Nexus that sends it to a radio.** Its name is in two tables of its own server (`rigctld_server.rs`:570 and 1126), which refuses it to other programs, and a test holds to that (`cat_broker_voice_mem_tests.rs`:298). Hamlib 4.7.1 doesn't send it on opening either: the driver can't read the power state, and nothing in `rig_open` sets it. One road is left: a program that connects to Nexus's inner rigctld (the "direct address") and sends `\set_powerstat 0` itself (Hamlib's `rigctl_parse.c`:5085).

## 5. What we could offer back
- **A driver for our open protocol** (`docs/protocol.md`): waterfall, meters, filter, TX lock and the exact power, none of which the Hamlib driver has. Its Icom driver shows the place: `crates/tempo-audio/src/civ/` owns the serial port, turns messages into state and serves Hamlib's text protocol inside, so the rest of Nexus needs no change. Ours would be `crates/tempo-audio/src/openpmr/` (frame, messages, state, spectrum, server), a third kind in `SpectrumKind` (`rigmodels.rs`:977) and a line in the model list. Its frame, commands, spectrum and engine files are about 8,000 lines with tests, and the server 8,900 more, for many models; ours is one radio, and our whole protocol in JavaScript is 1,069 lines (`web/oproto.js`). A middle job. Contributions there are signed off (`Signed-off-by`).
- **Smaller, sooner:** the PMR-171 and Q900 by name in its list; word of the Hamlib fix; word that the CW model is MIT now and has a second version; our FT8 comparison. Each is a friendly note to its author, on the owner's word.

## What was read, and what wasn't
Read: the overview; the parts of `NOTICE` on what is named here; the guides for APRS, CW, JS8 and sharing in part, the others by headings and searches; the opening of the source files named, not their whole code; Hamlib 4.7.1's opening code and PMR-171 driver in part; the DeepCW page, licence history and small model's tables; one Decodium file by search.
Not read: its remote, contest, logbook, map and voice code; its 3-D waterfall; the bodies of its decoders. Their decoders' figures are from their own notes. No decoder of theirs was set against ours.
