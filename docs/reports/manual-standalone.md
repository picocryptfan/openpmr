# Manual: standing on its own

A reader with OpenPMR should never need the maker's manual (V2.1, 42 pages, kept local). From d5a9165f3; no build or radio. Items 1 and 5 are one commit.

## Their topics and where ours covers them

"Was" is the state before this job. Numbers are our chapters.

| Their topic | Was | Now in ours |
|---|---|---|
| Overview, feature list, specifications | missing | 12 Specifications |
| "Read this first", after-sales, warranty | missing | 1 Warranty |
| Front panel, sockets (p. 4) | partly | 11, with drawings |
| Radio keys, digital microphone keys, encoder | covered | 3 The keys, 11 The hand microphone's keys |
| Main screen, rear panel, plug wiring, charging jack | covered | 3 The main screen, 11 |
| Band, mode, A/B, filter, spectrum, waterfall | covered | 3 The keys, The panels |
| Frequency entry | partly | 3 Entering a frequency |
| Split, AF, RF, USB audio format, RIT and XIT | covered | 3 The panels |
| RF gain, IF gain, NR advice; receive steps | partly | 3 Getting the most from receive |
| Antenna tuner, 5 W carrier on `.` | covered | 5 The radio's own tuner; 3 If you know the stock keys |
| NR, NB, PEAK | covered | 3 The panels, DSP |
| DMR menu | partly | 10 DMR (not built) |
| A-CALL auto-calls | partly | 7 CW: set-up and automatic calls; 4 A-CALL |
| GPS and compass, MUSIC, VSWR scan, APRS, ABOUT | covered | 3 The Apps grid, 7 |
| Frequency hopping, encryption | covered | 4 Crypt and hopping |
| Q-CHAT, MESSAGE (reserved), HAM-BOX phone app modes | doesn't apply: not in OpenPMR | 10 Not built |
| SET menu items | partly | 4 Coming from the stock SET menu |
| TX switched off from the factory (TX-EN) | partly | 4 same table; 5 TX lock |
| Power on and off, state kept | partly | 3 Turning on and off |
| Transmit power | covered | 5 Power, 12 |
| Volume, mic gain, handset set-up, SSB voice | partly | 5 Setting up your voice |
| FT8 by cable | partly | 7 A program on your computer |
| FT8 by Bluetooth | doesn't apply: not built | 10 Not built |
| CW set-up and sending | partly | 7 CW: set-up and automatic calls |
| FM, repeaters, sub-tones, tone burst | missing | 5 Working an FM repeater |
| RTTY | covered | 7 |
| Making and naming channels | partly | 3 Make and name a channel |
| PC channel programming | covered | 8 Channels |
| CAT control | partly | 8 Other programs |
| Control protocol appendix | missing | 8, link to protocol.md |
| Firmware upgrade | covered | 2 |
| Typing text (input methods) | missing | 3 Typing on the number keys |
| USB keyboard keys | covered | 3 |
| Battery and charger notes, USB 5 V limit | partly | 11 Battery, On the back |

## Unclear, wrong or mistranslated points in theirs

| Theirs says (in our words) | What is true for OpenPMR | How we know |
|---|---|---|
| Paddle drawing labels the tip contact "Dish" | It means dot: tip dot, ring dash. Not tried with a paddle on OpenPMR | their drawing; check: CW practice with a paddle |
| Knob table: left and right against up and down is hard to follow | In lists the knob moves as the right arrow does, the opposite way to the up arrow. Which way you turn it for that: not known | `uikeys.c` list_key; check: turn it on a radio |
| Two sockets take the same plug, with no warning | Easy to swap; 11 warns | their sizes, 11 |
| The charger "is only for charging" | Whether the radio runs while charging: not known | check: charger in, radio on |
| Network port reserved, does nothing | Stock V3.7.7 uses it for the maker's remote service; OpenPMR doesn't | stock-firmware.md §5 |
| No high SWR protection on VHF/UHF | OpenPMR's SWR trip is always on; it doesn't transmit on 2 m or 70 cm yet, and how well the radio reads SWR there is not known | `txprotect.c`; check: key into a known mismatch |
| Power adjusts, with no word of exceptions | In the stock, 2 m drive doesn't follow the power setting | vu-drive.md, vu-trace.md (read in the stock's code) |
| Update file is once written "FW-NEWW.bin" | `FW-NEW.bin` | install.md |
| To update, hold the power button | With a stick in, turning it on goes to the updater | tester-guide.md, 2 |
| Enter 14.270 MHz as 014270000 or 14.270000 | OpenPMR takes kHz: 14270 | `uikeys.c` uk_entry_hz |
| Repeater steps: "turn off the off-frequency", "analog mute", "preamble rate and duration", "dumb setting" | Split screen; CTCSS tone; tone burst pitch and length; sub-tone set-up. OpenPMR's burst is 1 s | stock-firmware.md §3 |
| RIT/XIT offset is the shown number times 20 Hz | Shown in Hz, plus or minus 1200 in 20 Hz steps | 3 The panels |
| NR and NB can't both be on | OpenPMR has a switch for each | `pmr171_menu_glue.c` |
| VSWR-TUNER is the SWR at which the tuner calls it matched | In the stock it is the SWR over which it tunes; OpenPMR has two settings | stock-firmware.md §3, 4 |
| Keep SWR under 1.5; threshold OFF means no limit | OpenPMR's trip is 2 to 10, default 3, never off. 1.5 is their advice | 6 |
| LSB at 7 MHz and below, USB at 14 and above | LSB below 10 MHz, USB from 10 MHz and on 60 m | 7 Sideband |
| Mic gain 70, compression 0, compressor off for AM | Other scales here (15 and 2 by default). Whether the compressor upsets AM: not known | 4; check: key AM, listen on a second receiver |
| CW takes its carrier from the USB or LSB side | CW has no sideband choice | 7 Sideband |
| Auto-calls 1 to 4 in one place, 1 to 5 in another | 8 slots; keys 1 to 4 held on the main screen | 3, 4 |
| 9 to 18 V, but 13.8 to 15 V at 6 A for full power | Both are theirs. TX is refused at 5.5 V or less and 18 V or more | 6 |
| Protocol appendix gives two ranges for side tone, garbled meter bits, two filter counts | Which is right: not known | check: query a stock radio; OpenPMR's own protocol is protocol.md |
| The compass "measures altitude" | Height comes from GPS, the compass gives heading | 3 GPS tile |
| "No reason return is supported" after activation | Reads either way: not known | check: ask Guohetec |

## Left

- Still not known: size of the radio, run time, receive current, sensitivity; the checks are in chapter 12.
- 23 unclear points: 16 settled, 7 with something not known. Chapter 12's 2 m and 70 cm row carries the `V/UHF TX` marker.
- Drawings: `docs/manual/img/` front, back, battery, numbered as chapter 11's tables. Socket places follow their drawings, not checked on a radio.

Next: nothing. A look at a radio would confirm the drawings' socket places.
