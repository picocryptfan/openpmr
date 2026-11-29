# coverage-design: the budget, our route for each row, the screen and link plans, the roadmap changes

Branch `coverage-design`, brief `docs/briefs/coverage-design.md`, 29 Nov 2026. Docs only; no device, no build, no web. Fork read at `pmr171` (read only). Brief and code: the size line in `build/merge-check.out` is the upstream `fw-i40h7.elf`, not ours, so the figures below are read from our `build/uhsdr/fw-i40h7-pmr171.elf` with `arm-none-eabi-size` and `nm`; the roadmap ends at item 74, not 75.

## 1. The budget (our image today, and each candidate)
Today, measured: flash, sectors 1-9 (1152 KiB): 566.8 KiB used (.text 577 052 B, .data 3 304, exidx 8), **585 KiB free**. AXI SRAM (512 KiB): 136.6 KiB static (.data plus .bss 136 616 B; the largest are the spectrum's `sd` 33.6 KiB, channel memories 31.3 KiB, `mmb` 10.1 KiB, NR 5.5 KiB); **375 KiB left for heap and stack**. SRAM1 (128 KiB): 3 KiB of DMA buffers, **125 KiB free**. Not in our linker script at all (from the H743's memory map, to check): DTCM 128 KiB (the boot test puts 40 B there), SRAM2 128 KiB and SRAM3 32 KiB (with SRAM1 one 288 KiB run from 0x30000000), SRAM4 64 KiB, ITCM 64 KiB: about 416 KiB unused. FreeDV is built in (`USE_FREEDV`, 1600 and 700D on the H7), as are the CW, RTTY and PSK decoders. No LAN stack is linked yet.

| candidate | flash | RAM | basis |
|---|---|---|---|
| FreeDV 1600, 700D | in the image: 27-102 KiB (symbol table: named functions to per-file symbols; a link map would settle it) | 2.5 KiB static plus a 5.1 KiB ring buffer; the modem's working set from the heap when the mode starts, 30-100 KiB | measured; heap estimated |
| CW, RTTY, PSK decoders | in the image: under 12 KiB each | under 1 KiB each, static | measured |
| FT8 (ft8_lib) | about 40 KiB (FFT is CMSIS's, already in) | about 175 KiB: one slot's spectrogram, 93 blocks x 2 x 2 oversampling x 480 bins over 3 kHz, a byte each (the deep dive's "about 200 KB" agrees) | estimated |
| FT4 | shared with FT8 | about 80 KiB | estimated |
| WSPR decode | about 30 KiB | 45 000 complex samples: 176 KiB as 16-bit, 352 KiB as float | estimated |
| SSTV | about 20 KiB | 10-20 KiB, line by line to the screen and SPI flash (a held 320x256 picture is 160 KiB) | estimated |
| APRS, KISS TNC, IL2P | 20-30 KiB | 10-20 KiB of packet buffers | estimated (vp-digi runs on an STM32F103, to check) |
| satellite Doppler (SGP4) | 15-25 KiB (the M7 has a double FPU) | under 4 KiB per satellite | estimated |
| SWR sweep plot | under 8 KiB | about 2 KiB for 256 points | estimated |
| band plans, memories | built (24), in the image | memories 31.3 KiB now | measured |
| logbook | under 15 KiB | a few KiB; about 128 B a QSO on SPI flash | estimated |
| LAN stack and the web app it serves | 40-60 KiB, plus 150-300 KiB of gzipped web app | 30-60 KiB | estimated |

- Fits together in flash: every row sums to about 250-350 KiB without the web app files, so all of them fit in the 585 KiB; with the web app in the image too, under 100 KiB would be left, so its files belong on the SPI flash once its size is known.
- RAM in turns: the always-on parts (decoders, TNC, SGP4, sweep, logbook, LAN) stay under about 120 KiB beside today's. FT8, FT4, JS8, WSPR, FreeDV's modem and a held SSTV picture each need a large working set, and the radio runs one of them at a time: one shared mode arena of about 256 KiB (SRAM1 to SRAM3 in the linker script, or the heap) holds whichever is on. WSPR keeps its samples as 16-bit to fit.
- PG3 SPI flash: our docs give the command set only (25-series, W25Q or GD25Q class, 4 KB erase), not the size, and the stock's use of it is not traced. Parts of that family run from 1 to 16 MiB; the JEDEC id read over SWD is read only (to check). Candidates for it: the logbook, memories past the config store, TLEs, SSTV pictures, voice keyer clips, the web app, fonts and languages, activation lists; a full read-only copy comes before any write.

## 2. Our route for each row (`docs/coverage.md`, column "our route")
77 rows (75 and two compatibility rows): radio 39, radio + web app 24, radio + our app 3 (QSL services, DX cluster, remote over the internet), closed 6, compatibility 4, outside the measure 1. "Where it runs" moved to `radio` for 8 rows on the budget: voice keyer, CW trainer, typed CW, Hellschreiber, NavTex and DSC, SSTV, M17, SWR sweep (38 radio, 34 radio + phone, 5 closed). Each row the deep dive gave to WSJT-X, JS8Call, fldigi, Pat or FreeDATA names our part: on the radio (FT8, JS8 modem, PSK, TNC, codec2 data modes) or built for the browser (WebAssembly: FST4, the WSJT modes, fldigi's modems, RADE, ardopcf, Mercury).

## 3-4. Screen plan and link plan
Done: `docs/screen-plan.md` (eight views and the linked view, rows, keys, what UHSDR's layout gives, what panelsim needs) and `docs/link-plan.md` (one protocol, LAN audio in the WebSocket since a page can't open UDP, where the page comes from, per platform, the `file://` test).

## Ten to build first, against the measure
1. The open protocol on USB with a spectrum push stream, and the web app on Web Serial (51, new 75): it is the base of all 24 web app rows.
2. FT8 and FT4 on the radio, with the mode arena (58, new 76): the most used digital mode, radio alone.
3. CW: decoder, keyer memories, typed CW, trainer, QRSS (36-38): five rows, most of the code in the image.
4. FreeDV 1600 and 700D checked on the radio (57): already built in.
5. APRS, KISS TNC and IL2P (60): three rows radio alone, and VHF Winlink rides on it.
6. Band plans, memories, scanning, directory import (24, 47): four rows of table work.
7. The LAN service that serves the web app (46): every browser, iOS included.
8. The SPI flash's id and a file area, then the logbook with ADIF in the web app (new 77, 65).
9. Small decoders on the radio: SSTV, Hellschreiber, NavTex and DSC (66, new 78): four rows.
10. JS8 on FT8's code, with its chat in the web app (59).

## Roadmap changes (the coordinator applies what the owner agrees to)
- 28: "Compatibility: USB audio, CAT and PTT tested with WSJT-X, JS8Call, fldigi, Pat with ardopcf, FreeDATA, Mercury and Hamlib, one test per program"; the rules line on FT8, JS8Call and FreeDATA from 0.3 says "as compatibility".
- 31, 33-35: built to `docs/screen-plan.md` (the common frame, views 1 and 4), a panelsim scene per view. 45: a baud and throughput test of the module's UART, SPP or BLE from it. 46: serves the web app and the protocol over http and a WebSocket.
- 51: the spectrum as a push stream, rate and points set by the client; audio on USB and in the LAN WebSocket, none on Bluetooth. 52-54: the web app first (75); native Linux and Android apps for what a page can't do (QSL signing, telnet clusters, the internet tunnel, SvxLink-style links); iOS by the LAN page. 55: WireGuard inside our app.
- 57: 1600 and 700D on the radio, RADE in the web app. 58: FT8 and FT4 with ft8_lib in the mode arena (76). 59: JS8's modem from FT8's code, chat in the web app. 61: codec2's data modes with our ARQ in the web app. 62: WSPR decode in the arena as 16-bit.
- 65: the logbook on the SPI flash (77), ADIF in the web app. 66: SSTV on the radio. 67: speech from the browser. 71: D-STAR, Fusion, P25 and NXDN join DMR as one item.
- New: 75 the web app on Web Serial and the LAN page (0.6, before 53); 76 the mode arena, one large working set at a time in SRAM1-3 (0.7, before 58); 77 the SPI flash's id, a read-only copy, then a file area (0.5, before 40, 49, 65); 78 small decoders on the radio: Hellschreiber, NavTex, DSC, WeFax (0.8); 79 modems built for the browser: fldigi's, ardopcf, Mercury, FST4 and the WSJT modes (0.8); 80 a Winlink mail client in the web app (0.8, after 60, 79); 81 spots, cluster, QSL and activations (0.8); 82 a contest logger in the web app (0.8); 83 M17 on the radio (later).
- Deep dive, taken: 28's split (as compatibility), 47's Open Repeater, 57's split, 71's grouping, items for rows with none (grouped above). Not taken: its fourth pick as the route to done (other programs become compatibility), TCI in 51 (only other programs use it: later), Tailscale on the host (other software).

## Questions for the owner
1. Web app first, native Linux and Android apps only for what a page can't do? Recommend yes; if you say nothing, the plan goes that way.
2. A read-only copy of the PG3 SPI flash over SWD in a later device job, no writes? Recommend yes; if you say nothing, its rows wait and the plan assumes 2 MiB.
3. An iPhone app (Apple's yearly developer fee would be yours)? Recommend no for now, iOS uses the LAN page; if you say nothing, no iOS app.
4. Do internet radio, weather and flights count toward done? Recommend no (not ham radio needs); if you say nothing, they stay outside the measure.
5. The `file://` test in `docs/link-plan.md` (2 minutes, desktop Chrome)? If you say nothing, the USB drive route waits.

## To check
- SPI flash size (JEDEC id over SWD, read only) and what the stock keeps there.
- The H743's RAM banks and their clock enables (RM0433); FreeDV 700D's heap high-water on the radio; per-object sizes from a link map in the next build.
- ft8_lib's RAM and licence; vp-digi and pico_tnc licences; OpenRTX's M17 on the STM32F405 and a flat FM path on this radio.
- Which of QRZ, eQSL, Club Log, POTA, SOTA, hamqsl, PSK Reporter answer a page (CORS); an HTTP DX spot feed.
- WebAssembly builds of rade_c, ardopcf, Mercury and fldigi's modems, and their CPU on a mid-range phone.
- The spectrum's rows in UHSDR's 320x240 layout (panelsim's `main` manifest).

## Checks
`make -s -C firmware check test` on dd02120 (docs only since): exit 0, 13 ok lines, 0 failure lines, 2 suites skipped (si5351 and flash store read the fork at `../uhsdr`, which this worktree lacks).

## Next
All five items done. For the coordinator: merge, ask the questions, apply the roadmap changes agreed.
