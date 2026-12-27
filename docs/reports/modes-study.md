# Modes and decoders: what we have, what we don't, where each belongs (27 Dec 2026)

## Summary
1. On the radio now: SSB, AM, FM, CW, RTTY, PSK31/63/125, FT8, FT4, JS8, WSPR, Olivia/Contestia, Feld Hell, SSTV (4), WeFax, NavTex, DSC, APRS 1200; FreeDV 1600/700D (being removed).
2. The app shows what the radio decodes; it has no audio modems of its own for the missing modes. Today a computer on plain DIGI (audio over USB) can run WSJT-X or fldigi for audio modes.
3. Cheapest next steps: more RTTY, SSTV, PSK and Olivia settings, then packet 300 baud, IL2P and FX.25 (code exists, not built in).
4. Marine and air additions worth having on the radio: AIS, SELCAL, ATIS, SAME, ACARS, POCSAG. ADS-B is 2 MHz wide: the radio can neither receive nor make it.
5. Rough flash for every new radio pick: about 57 KB, against about 190 KB free now and about 160 KB more when FreeDV leaves. Estimates, not builds.
6. Closed or partly closed: VARA, VarAC, PACTOR (upper levels), AMBE voice modes.
7. AIS receive and send by this radio's FM path are not shown either way.
8. RADE: the DMR chip runs its maker's firmware; no way to run our code on it is documented. The open question is whether the M7 can run RADE V2 receive.
9. "Not checked" marks a line with no source or file read for it.
10. Use figures are PSK Reporter reception reports over 2 hours, fetched 27 Dec 2026; they miss voice, pictures and most utility signals.

## How to read the tables
- Where: the first table is radio and app ("both"), the second app only. Everything on both tables belongs in the app.
- Have: R = radio receive, T = radio send, - = missing. Size: S table or setting, M new decoder on parts we have, L new modem or codec.
- "switch" in Send: behind a TX protection switch, off by default.
- Flash for a new line is by likeness to a decoder of ours (see "Sizes and room"). RAM: one decoder is open at a time in the 256 KB arena, so lines are not added up.

## Both (radio and app)
| Mode | Have | Speeds and submodes (ours; missing) | Size | Flash, RAM | Send | Use (2 h) and source |
|---|---|---|---|---|---|---|
| SSB, AM, SAM, FM, NFM, WFM | R T (WFM R) | SAM by holding MODE in AM | - | in image | talk | `uikeys.h:222`; `development/hidden-settings.md:108` |
| CW | R T | receive 5-50 WPM; keyer 5-48; typed 5-60; fldigi sends 5-100 | S | +0.5 KB | QSO | 31,024; `textrx.h:34`, `ui_configuration.h:61`, `cwtext.h:15`, fldigi `confdialog.fl:3263` |
| QRSS, DFCW beacon | T | dot 1-120 s; no QRSS receive | M (rx) | app for receive | beacon | `cwtext.h:17`, `pmr171_cwtext_glue.c:64` |
| RTTY | R T (typed from app) | 45.45, 50 baud; shifts 85, 170, 200, 425, 450, 850. Missing 56, 75, 100, 110, 150, 200, 300 baud; 23, 160, 182, 240, 350 Hz | S | +0.5 KB | QSO, contest | 139; `rtty.c:191-204`; fldigi `confdialog.fl:470-471` |
| PSK31, 63, 125 (BPSK) | R T | missing PSK63F, 250, 500, 1000 | S | +2 KB | QSO | 102 (PSK31); `psk.c:427-431`, `textrx.h:138` |
| FT8, FT4 | R T | 15 s and 7.5 s | - | in image | QSO | 3,531,211 and 104,401; `pmr171_ft8_glue.c:2` |
| FT2 | - (host code) | FT4 frame at twice the rate | M (glue) | +5 KB, on FT8's parts | QSO | 409; `ft2.h:2`, not in the Makefile |
| JS8 | R T | Normal, Fast, Turbo, Slow; missing Ultra (host only) | S | +1 KB | chat | 15,619; `js8_modem.c:16-20`, `js8_run.c:39` |
| WSPR | R T | 2-minute only | - | in image | beacon | 89,233; `wspr.h:15` |
| Olivia, Contestia | R T | 4/125, 4/250, 8/250, 8/500, 16/500, 16/1000, 32/1000, 64/2000; fldigi has more pairs | S | +0.2 KB | QSO, nets | 37; `pmr171_olivia_glue.c:35`, fldigi `globals.cxx` |
| Feld Hell | R T | 122.5 baud, 2.5 characters a second | - | in image | QSO | not known; `hell.h:2-5`, `pmr171_hell_glue.c:2` |
| Other Hells | - | see the Hell section | S to M | +4 KB | QSO, nets | club nets (below) |
| SSTV | R T (picture from app) | Martin M1, Scottie S1, Robot 36, PD120. Missing Martin M2-M4, Scottie S2, DX, Robot 24, 72, 8/12/24 BW, Wraase SC-2 120/180, PD50, 90, 160, 180, 240, 290, Pasokon P3, P5, P7 | S | +1 KB; widths over 640 need a wider line buffer (which modes: not checked) | pictures | not known; `sstv.c:44-47`; slowrx `modespec.c` |
| WeFax | R | 60, 90, 120, 240 lpm; IOC 576, 288 | - | in image; RAM 7 KB + 3.6 KB | none planned | `pmr171_dec_glue.c:105-133`, `wefax.h` |
| NAVTEX, SITOR-B | R | 100 baud, 170 Hz; amateur SITOR-B text not offered apart | S | +0.5 KB | switch | `navtex.h:2` |
| DSC (marine distress and calls) | R | MF/HF 100 baud; VHF channel 70 1200 baud | S (send) | +2 KB to send | switch | `dsc.h:5-8` |
| APRS, AX.25 1200 (FM) | R T | Bell 202; KISS TNC | - | in image | position, messages | PKT 28; `pmr171_aprs_glue.c:2`, `decrx.c:160` |
| Packet 300 (HF) | - (modem written) | 1600/1800 Hz | S | +0.5 KB | QSO, HF APRS | `afsk.h:52`; `decrx.c:160` opens 1200 only |
| IL2P, FX.25 | - (host code) | receive for both; IL2P framing for send | S-M | +8 KB (not measured) | with packet | `docs/reports/il2p.md`, `fx25-rx.md`; not in the Makefile |
| Packet 9600 (G3RUH) | - | needs flat FM audio wider than voice; not checked on this radio | M | +5 KB | QSO, satellites | not checked |
| AIS (ships) | - | GMSK 9.6 kbit/s, 161.975 and 162.025 MHz, 25 kHz | M rx, L with send | +6 KB rx | switch | sigidwiki AIS; see the AIS section |
| SELCAL (air) | - | tone pairs from 16 tones; HF and VHF, about 1.5 kHz | M | +2 KB | switch | sigidwiki, Wikipedia SELCAL |
| ATIS (inland marine VHF) | - | FSK 1200 Bd on FM, 12 kHz; our DSC and packet demodulators | M | +2 KB | switch | sigidwiki ATIS |
| SAME (weather-radio alerts) | - | 162.400-162.525 MHz FM; bit rate not checked | M | +3 KB | switch | Wikipedia SAME |
| ACARS (VHF air data) | - | AM, MSK, 129-137 MHz, 5 kHz; bit rate not checked | M | +4 KB | switch (AM transmit of MSK: not checked) | sigidwiki ACARS |
| POCSAG (paging) | - | FSK on FM, about 9 kHz | M | +4 KB | ham paging | sigidwiki POCSAG |
| SITOR-A / NBDP | - | ARQ FSK, 3-30 MHz, 350 Hz | M | +2 KB, on NavTex's demodulator | switch | sigidwiki SITOR-A |
| Beacon idents: NDB, VOR, ILS | - (CW decoder exists) | Morse on AM: NDB long and medium wave, VOR 108-117.95 MHz; ILS not checked | S | +1 KB | switch | Wikipedia NDB, VOR |
| 406 MHz distress beacons | - | BPSK, short bursts; bit rate not checked | M | +3 KB | switch (narrow BPSK from the radio's transmit path at 406 MHz: not checked) | Wikipedia Cospas-Sarsat |

## App only
| Mode | Have | Speeds and submodes | Size | Why app only | Send | Use (2 h) and source |
|---|---|---|---|---|---|---|
| FreeDV 1600, 700D, 700E, RADE | R T (1600, 700D) | RADE V1 about 2.1 kHz, V2 about 820 Hz | L | decided: not on the radio | talk | 577; `freedv_uhsdr.c:411`; radae README |
| M17 | - | open 4FSK voice, open vocoder | L | little seen; new modem and codec | talk | not known; m17project.org |
| DMR, dPMR | - (host driver) | the module's SCT3258 does both on chip | L | on the radio only if the module work is done (`docs/dmr-design.md`) | talk | `dmr_call.h:2`, not in the Makefile |
| D-STAR, Fusion (C4FM), P25, NXDN | - | 6.25 or 12.5 kHz | L | need their vocoders (proprietary, not checked per mode) | talk | sigidwiki pages |
| QPSK31-500, 8PSK125-1200, PSKR, multi-carrier PSK | - | fldigi's list | M | little use | QSO, files | PSK other: 1; fldigi `globals.cxx` |
| MFSK4, 8, 11, 16, 22, 31, 32, 64, 128 (and L) | - | | M | little use | QSO | not listed; fldigi `globals.cxx` |
| DominoEX Micro, 4, 5, 8, 11, 16, 22, 44, 88 | - | | M | little use | QSO | 2; same |
| THOR Micro, 4, 5, 8, 11, 16, 22, 25, 50, 100 | - | | M | little use | QSO | not listed; same |
| MT63 500, 1000, 2000 (short, long) | - | | M | wide, little use | nets | not listed; same |
| Throb 1, 2, 4; ThrobX 1, 2, 4 | - | | M | little use | QSO | not listed; same |
| FSQ, IFKP | - | | M | little use | chat | FSQ 4; same |
| fldigi OFDM 500F to 3500 | - | | L | little use | files | not listed; same |
| JT4, JT9, JT65, Q65, MSK144, FST4, FST4W, Echo | - | WSJT-X's weak-signal set | M-L | EME, meteor scatter, LF: a computer is there anyway | QSO, beacon | MSK144 57, JT65 30, Q65 12, JT9 4, FST4W 391; WSJT-X guide `protocols.adoc` (Echo not checked) |
| PI4, Opera, OHFD, ROS, JTTY | - | | not checked | little use; specs not read | beacon, QSO | JTTY 45, PI4 31, Opera 19, OHFD 40, ROS 1 |
| ARDOP | - | open | L | a whole modem and link layer | Winlink | not known |
| Mercury, FreeDATA, our ARQ over codec2 DATAC | - (DATAC and ARQ host only) | DATAC0, 1, 3, 4, 13 | L | files and mail live in the app | files | `datac.h:14`, `arq.h:1` |
| VARA (HF, FM), VarAC | - | closed | - | cannot be rebuilt; runs beside us on a computer | mail, chat | VarAC 3,907; rosmodem, varac-hamradio.com |
| PACTOR 1-4 | - | upper levels proprietary (which: not checked) | - | the maker's hardware modem | mail | p4dragon.com |
| KG-STV, digital SSTV (EasyPal) | - | KG-STV 4FSK or MSK, 0.5-2.5 kHz; EasyPal not checked | L | little use | pictures | sigidwiki KG-STV |
| Horus and RTTY balloon telemetry | - | not checked | M | only during flights | none planned | projecthorus wiki |
| ALE 2G | - | MFSK, 3-28 MHz, 2 kHz | M | not amateur traffic, mostly | switch | sigidwiki ALE |
| ALE 3G, STANAG 4285, MIL-STD-188-110 | - | 4285: PSK, 2.75 kHz | L | utility; enciphering not checked | switch | sigidwiki STANAG 4285; others not checked |
| HFDL (air, HF) | - | PSK, 2.4 kHz, 2.9-22 MHz | L | equaliser and FEC: a big modem | switch | sigidwiki HFDL |
| VDL mode 2 (air) | - | D8PSK 31.5 kbit/s, 25 kHz, 118-137 MHz | L | big modem | switch (25 kHz of D8PSK from the 48 kHz IQ transmit path at VHF: not checked) | sigidwiki VDL-M2 |
| NAVDAT (marine) | - | not checked (the pages did not load) | L | not checked | switch | not checked |
| DRM broadcast | - | 4.5-20 kHz | L | broadcast audio codec | none (broadcasting) | sigidwiki DRM |
| ADS-B (air) | - | 1090 and 978 MHz, pulse position, about 2 MHz | - | **the radio cannot receive or send it**: far wider than its 48 kHz IQ. The app can only show outside data | **cannot** | sigidwiki ADS-B |

## Range and bandwidth
- The receive dial runs 100 kHz to 2 GHz (`docs/hardware-reference.md:591-600`), so every frequency above is inside it. How well it receives at each has not been checked here.
- IQ is 48 kHz and FM comes through the BK4819: signals up to about 25 kHz are possible in principle, 2 MHz is not.
- Data decoding of AM or FM signals on the air and marine VHF bands has not been tried on this radio. What it can transmit outside its tested paths is not checked.

## AIS, for a small boat without AIS
- Channels 161.975 and 162.025 MHz, 25 kHz, GMSK at 9.6 kbit/s (sigidwiki AIS).
- Messages that matter: 1-3 (Class A position), 5 (Class A name and voyage), 18 and 19 (Class B position), 24 (Class B name and call), 14 (safety text) (gpsd AIVDM page). AtoN (21) and SART details: not checked.
- Access: Class A and base stations reserve slots themselves (SOTDMA). Class B comes as "CS", which listens just before its slot and then sends, and "SO", which uses Class A's method (Wikipedia AIS). Slot length, slots a minute and report intervals: not checked.
- Receive needs first: FM audio (or IQ) wide and flat enough for 9600 GMSK, a bit clock, HDLC framing (we have it for packet) and the frame check, a message parser, and a list or plot on the radio and app. One channel at a time with one receiver.
- Send needs: the boat's own MMSI, a GPS fix (the radio has GPS input), UTC slot timing to the GPS second, carrier sense in the slot (CS) or a slot map (SO), message 18 and 24, fast key-up, and the switch. SO is the larger job.
- Can the BK4819 path carry 9600 GMSK: **not known**. Nothing in `docs/hardware-reference.md` or `docs/reports/packet-bench.md` says so either way; our measured packet work is 1200 baud AFSK. IQ reception and our own FM demodulator is the other receive route, also untested.
- Tests on a radio: (1) receive: tune a channel near shipping, record the FM audio and IQ, and decode on a computer with an open AIS decoder; count frames against a known receiver. (2) Send, into a dummy load only: feed GMSK through the FM transmit path and through IQ, check deviation, spectrum and bit errors with an SDR, and measure the key-up time against the slot.

## Sizes and room (estimates)
- `arm-none-eabi-nm -S -l` on `b12-14350f7f3.elf`, code with a source line, KB: NavTex 2.4, DSC 2.0, two-tone FSK 1.3, WeFax 5.1, SSTV 1.7, AFSK and AX.25 5.3, APRS glue 4.4, decoder glue 13 and core 7.6 (shared), CW 2.6, RTTY 2.2, PSK 4.7, Olivia 4.8, WSPR 10.6, JS8 modem 14.9, FT8 engine 12.0, Feld Hell 0.7. Inlined code counts in its caller and unnamed tables are left out, so these run low.
- RAM from the sources: SSTV 13.6 KB (`docs/reports/sstv.md`), WeFax 7 KB plus a 3.6 KB ring.
- Room: about 61 KB in bank 1 and 129 KB in sectors 8-11 (as given for this study). FreeDV gives back about 160 KB (an estimate from symbol names; my count of FreeDV code with a source line was only 38 KB, without tables). Which bank that frees: not checked.
- New radio picks: amateur (RTTY to Hell) about 23 KB; marine, air and 9600 about 34 KB; in all about 57 KB, for receive, plus DSC's send. Send for the other marine and air lines is not counted.

## Order to work down
Radio and app, small ones on decoders we have:
1. RTTY bauds, shifts and stop bits. 2. SSTV Scottie S2, DX, Martin M2, Robot 72, PD50 to PD290. 3. PSK250, 500, 63F.
4. Packet 300 baud. 5. IL2P and FX.25 receive. 6. Olivia and Contestia pairs. 7. SITOR-B text.
8. Morse idents on AM. 9. JS8 Ultra. 10. FSK Hell-105 and 245 (after the Hell study).
Then by use and size: AIS receive, FT2, SELCAL, ATIS, SAME, ACARS, POCSAG, packet 9600, 406 MHz, SITOR-A; AIS send after its tests.
App suite: the audio modes a browser can run over USB audio first (RADE, MFSK, DominoEX, THOR, MT63, the PSK family, the JT set), then ARQ and mail, then the utility modems.
Proof: the same audio through fldigi, WSJT-X, slowrx, Dire Wolf or another open decoder (the `decoder-refs` containers), then on air. Marine and air: record real traffic and compare.

## What a useful Hell decoder needs (on hold until its own study)
Ours (`firmware/hell`): Feld Hell only; on-off keyed tone (receive centre 1000 Hz), 14 half-pixels a column, 245 a second (`hell.h:2-7`). Send from the radio glue (`pmr171_hell_glue.c`).
| Variant | What differs | Who uses it | Job |
|---|---|---|---|
| Feld Hell | 122.5 baud on-off | general use (how much: not known) | have |
| Slow Feld, Feld X5, X9 | same shape, other pixel rate (rates: not checked) | not known | S |
| FSK Hell-105 (also called FM Hell) | frequency shift keyed, narrow | the Feld Hell Club's nets, by their nets page (the page text fetched for this study did not show it, so read the page itself); Wikipedia: the most common FM variant | S-M, on `fsk.c` |
| FSK Hell-245, Hell 80 | other shift and pixel shape (not checked) | not known | S-M |
| PSK Hell | brightness in the phase change | not known | M |
| Duplo Hell | two columns at once on two tones (980 and 1225/1470 Hz) | not known | M |
| C/MT and S/MT Hell | a tone per row, read on a waterfall | not known | M |
| GL Hell and others | not checked | not known | not checked |
Variant names: fldigi `globals.cxx` (Feld, Slow, X5, X9, FSK 245, FSK 105, Hell 80) and Wikipedia Hellschreiber. hellschreiber.com has history and club links; frequencies there were not read.
To work people a user needs: FSK Hell-105 for the nets; a scrolling picture on radio and app with each row twice; a tuning aid; slant and phase adjustment; reverse for the sideband; typing and macros on radio and app; a log entry. Which of these we already have beyond Feld receive and send: not checked.

## Could the DMR module help with RADE?
Known:
- The module's chip is the SCT3258TD, a DMR and dPMR baseband with a DSP core and on-chip memory. Its firmware sits in its own flash; the host sends a 2048-byte boot loader and the chip then loads that firmware (datasheet v2.0, sections 1 and 2; `docs/dmr-design.md`). The datasheet puts application programming on the host processor. No SDK, instruction set, speed or memory size for user code was found in what was searched.
- Ports: an 8-bit host port (packets) and two TDM serial ports, one to the audio codec (16 bits a channel; the timing table shows 24 kHz) and one to an optional external vocoder. Recording and playback pass the encoded voice bit stream to the host, not samples (datasheet 7.2). In analog mode its filters can be bypassed for flat 0-12 kHz audio (8.1). Packet types carry "vocoder bypass" and "codec bypass" bits (`docs/dmr-design.md`).
- RADE V2: OFDM, about 820 Hz wide; modem samples at 8 kHz, speech at 16 kHz (radae and rade_c READMEs). int8 weights counted from `rade_c/src`: V2 decoder 1,372,160 bytes, V2 encoder 860,160, V1 decoder 834,560.
- RADE V1 (arXiv 2505.06671): encoder and decoder 32 MMAC/s, the FARGAN voice 300 MMAC/s; FARGAN has 820,000 parameters (arXiv 2405.21069). V2's operations a second: not found. freedv.org's page was opened; no compute figure taken from it.

What follows:
- With the maker's firmware the chip cannot run the RADE networks or FARGAN. At most it is a second audio path, which the main board does not need.
- The 480 MHz M7 would need about 0.7 multiply-adds every cycle for V1 receive (332 million a second), before the modem and the rest of the radio. That is not shown to work and not shown to fail. V2 decoder weights alone do not fit the free internal flash (about 350 KB after FreeDV); they would have to come from the SPI NOR flash (size and speed not checked), or the voice stays in the app.
- Splitting the work between the two chips has no path until code can run on the SCT3258.

Not known: what the boot loader can be made to do; what the bypass bits put on which port; the chip's speed and memory; V2's compute load.
Tests that would settle it:
1. No radio: compile rade_c's V2 receive and FARGAN for a Cortex-M7 and count cycles per frame on an STM32H7 board, weights in RAM, then from SPI flash.
2. On a radio, receive only, module on: the version reads, then a packet with codec bypass and one with vocoder bypass, watching the host port and codec lines for samples.
3. Ask the maker (or CML, who sell it) whether user firmware or an SDK exists.

## Built but not wired, and stubs
- Not compiled into the firmware: `firmware/ft2`, `firmware/datac`, `firmware/arq`, `firmware/dmr`, `firmware/packet/{il2p,fx25,pktrx}` (`decrx.c` includes `pktrx.h` but opens its own AFSK and HDLC path). There is no `firmware/m17` folder.

## Next
- Fill the "not checked" items: SAME, ACARS and 406 MHz bit rates; AIS slot figures; NAVDAT; PD widths; SPI flash size; use figures for SSTV, Hell and voice.
- Hell's own study. The RADE cycle count (test 1). The AIS receive recording (AIS test 1).
