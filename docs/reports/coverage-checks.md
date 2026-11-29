# coverage-checks: public facts checked

Checked 29 Nov 2026 (UTC) by web lookups and plain header requests. Sure = read on the primary page or measured; Medium = secondary source or my memory; Low = guess.

## 1. STM32H743 RAM
- Banks (ST datasheet DS12110 and the search summary of AN4891; [datasheet](https://www.st.com/resource/en/datasheet/stm32h743vi.pdf), [AN4891](https://www.st.com/resource/en/application_note/an4891-stm32h72x-stm32h73x-and-singlecore-stm32h74x75x-system-architecture-and-performance-stmicroelectronics.pdf)): ITCM 64K at 0x00000000; DTCM 128K at 0x20000000; AXI SRAM 512K at 0x24000000; SRAM1 128K 0x30000000; SRAM2 128K 0x30020000; SRAM3 32K 0x30040000; SRAM4 64K 0x38000000; backup 4K 0x38800000. Sure (sizes, addresses).
- Clock enables, read from ST's CMSIS header ([stm32h743xx.h](https://github.com/STMicroelectronics/cmsis_device_h7/blob/master/Include/stm32h743xx.h)): RCC_AHB2ENR SRAM1EN bit 29, SRAM2EN bit 30, SRAM3EN bit 31; RCC_AHB4ENR BKPRAMEN bit 28 (and BDMAEN bit 21). No enable bit for AXI SRAM, DTCM, ITCM or SRAM4 appears in the header. Sure.
- Bus masters ([ST community article](https://community.st.com/t5/stm32-mcus/dma-is-not-working-on-stm32h7-devices/ta-p/49498)): DMA1 and DMA2 reach AXI SRAM and SRAM1-4 but not DTCM or ITCM; BDMA reaches SRAM4 and backup RAM only; MDMA reaches all. Medium: one AN4891 snippet hinted BDMA also reaches SRAM1-3, so confirm in RM0433's bus-matrix table before relying on it.
- 256 KiB shared area: SRAM1+SRAM2 are adjacent (0x30000000-0x3003FFFF), DMA1/2 reachable, need bits 29 and 30 set first; or AXI SRAM (no enable, but the cache and the DMA rules apply). DTCM only if no DMA touches it. Audio on DMA1/2 works in either; audio on BDMA must use SRAM4.
- Not done: RM0433 itself timed out twice; table cells above come from secondary text.

## 2. ft8_lib
- Licence MIT; encodes and decodes FT8 and FT4; the example decoder needs a little under 200 KB RAM (README says so; whole 15 s window held as spectral magnitudes). Sure. [kgoba/ft8_lib](https://github.com/kgoba/ft8_lib)
- README says it runs on STM32F7 boards fast enough for real work, but the board code is not in the repo. No STM32H7 project found. FT4 RAM and the 12 kHz case: not stated. Medium.
- Related: [howard0su fork](https://github.com/howard0su/ft8_lib) adds FST4/FST4W and low-RAM tricks (shared FFT, rotating waterfall); [DX-FT8](https://github.com/WB2CBA/DX-FT8-FT8-MULTIBAND-TABLET-TRANSCEIVER) is a standalone transceiver built on ft8_lib ideas (MCU not confirmed); [e04/ft8js](https://github.com/e04/ft8js) is a WASM build of it (FT8 only).

## 3. APRS on a microcontroller
- [vp-digi](https://github.com/sq8vps/vp-digi): GPL-3.0. 1200 Bd Bell 202, 300 Bd Bell 103, 9600 Bd G3RUH, 1200 Bd V.23; AX.25 plus FX.25 (not IL2P); KISS; digipeater, beacons. Targets STM32F103 and F302. RAM not stated. Sure.
- [amedes/pico_tnc](https://github.com/amedes/pico_tnc): BSD-3-Clause. Bell 202 AFSK with no modem chip, KISS, UI digipeat. No 300 baud, no IL2P. RAM not stated. Sure for licence, Medium for baud (1200 only per the Japanese README). Forks exist ([pfiliberti](https://github.com/pfiliberti/pico_tnc), full TNC command set).
- No IL2P MCU implementation found in these. A licence note: vp-digi is GPL-3.0, which fits the GPLv3 fork; pico_tnc BSD is the easier to reuse.

## 4. Web services from an http:// LAN page or file://
Plain GET with an Origin header of http://192.168.1.50, no login, 29 Nov 2026:
- POTA API ([api.pota.app](https://api.pota.app/spot/activator)): ACAO `*`. Answers a page, no key. Sure.
- SOTA API ([api2.sota.org.uk](https://api2.sota.org.uk/api/spots/5/all)): ACAO `*`. Answers a page, no key for spots. Sure.
- Spothole DX spot aggregator ([spothole.app](https://spothole.app/api/v1/spots?limit=1)): ACAO `*`. Answers a page. Sure.
- PSK Reporter MQTT over WebSocket ([docs](https://www.mqtt.pskreporter.info/)): free, no login; port 1885 for http pages, 1886 for https. Answers a page, but filter hard (hundreds of spots a second). The HTTP query API sends no ACAO, so it needs a proxy. Sure.
- hamqsl solar XML ([hamqsl](https://www.hamqsl.com/solarxml.php)): no ACAO header, so a page cannot read it; needs a server or the radio's own relay. Sure.
- QRZ XML ([xmldata.qrz.com](https://xmldata.qrz.com/xml/current/)): ACAO `*` on the endpoint, but lookups need a paid-subscription login session key (not tried). Needs key. Medium.
- eQSL and LoTW: answer HTML with no ACAO; need the user's login; need a server. Medium (not logged in).
- Club Log: API needs a key and an account (403 without); needs a server or key. Medium.
- file:// pages send Origin null, which `*` allows; https pages cannot call http endpoints or ws:// (mixed content), so the LAN page stays http.

## 5. Modems already in WASM or JS
- RADE: [rade_c](https://github.com/freedv/rade_c) is BSD-2-Clause. [rade-tx](https://github.com/jacintomfr/rade-tx) builds it to WASM (V1 only; needs WASM SIMD; modules 4.8 and 5.5 MB; on a desktop TX about 4% of a core, RX 7-8%; no phone figures; its own licence not stated, third-party notices BSD). [wfweb](https://github.com/adecarolis/wfweb) (GPL-3.0) reports RADE at about 40% CPU on a 2020 laptop i5. Medium.
- wfweb also ships WASM for Direwolf packet/APRS, JS8Call-improved, FT8/FT4 (ft8ts), SSTV (Rust), with DeepCW and DeepRTTY via ONNX. Good source of prebuilt, committed modules. Sure.
- ardopcf: MIT ([pflarue/ardop](https://github.com/pflarue/ardop)); plain C; upstream discontinued; no WASM build found. Mercury ([Rhizomatica](https://github.com/Rhizomatica/mercury)): native only, no WASM target found; its UI uses a WebSocket server. Sure for "none found".
- WSJT modes: no WASM of FST4, JT65 or Q65 found; decoders are Fortran under GPLv3 (WSJT-X). [wsjt-rusty](https://github.com/aughey/wsjt-rusty) is GPL-3.0+ with a browser FT8 receiver only. fldigi: no WASM found (GPL-3.0). Medium.
- codec2 is LGPL-2.1; voice-only WASM builds exist ([codec2-web](https://github.com/belteshazzar/codec2-web), 193 kB). No browser build of the datac0/1/3 data modes found; would be our own Emscripten build.

## 6. OpenRTX M17 on STM32F405
- 168 MHz, 192 kB RAM class ([slides](https://www.darc.de/fileadmin/filemounts/distrikte/p/Distrikt_P/Dokumente/IU2KWO_M17_OpenRTX.pdf)). Codec2 3200 needs about 31-32 kB heap plus about 16 kB decoder stack ([PR note](https://github.com/baitisj/blowfang/pull/182), [codec2 issue](https://github.com/drowe67/codec2/issues/27)). No CPU percentage published. Medium.
- Flat FM path: the slides describe MCU-to-RF and RF-to-MCU baseband of DC to about 3 kHz, with the modem in software, so the radio needs an unfiltered discriminator-and-modulator path. Medium (not stated as a requirement; inferred, plus the M17 spec's flat-response need from memory).

## What changes in coverage-design
- Arena: SRAM1+SRAM2 (enable bits 29, 30) is the 256 KiB candidate; confirm the audio DMA masters against RM0433 first.
- FT8: fits in about 200 KB, so the arena must hold it alone; FT4 at 12 kHz still unmeasured: measure on the board.
- APRS: reuse vp-digi (GPL fine) for 300/1200/9600 + FX.25 + KISS; IL2P must be our own.
- Web app: POTA, SOTA, Spothole and PSK Reporter MQTT work from a page; solar, QRZ, eQSL, LoTW, Club Log need the radio or a phone-side helper. Plan on prebuilt WASM from wfweb for Direwolf/FT8/JS8/RADE (GPL-3.0 compatible).
- Skip ardopcf/Mercury in the browser; list as phase two.
