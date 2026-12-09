# DMR on OpenPMR: the module and the plan

Design only (dmr-1, 9 Dec 2026). Sources: a static reading of the stock V3.7.6 app from this unit's SWD backup (addresses below are in it), and the chip maker's public SCT3258 datasheet (v2.0) and CT3258 packet document, read but not copied. No device, no build. Confidence: high, medium or low on each finding; what is not known says so.

## The module

- Chip (high): the "SCT3258TD" on the module is Wuxi Sicomm's SCT3258, a DMR (ETSI TS 102 361, Tier 1 and 2) and dPMR (TS 102 490, TS 102 658) baseband. It runs layers 1 to 3 on chip, with a 4FSK modem (9600 bit/s DMR, 4800 dPMR), an AMBE+2 vocoder built in, analog FM voice with CTCSS and DCS, and 16-bit voice encryption as an option. The stock's "Sicomm" version block names the same maker. The datasheet says QFN64; this one is marked LQFP-64: the difference is not explained.
- Ports (high, datasheet): an 8-bit host port (HPI, slave only, Intel or Motorola style, 16-bit words sent most significant byte first), two TDM serial ports (one for an external codec, one for an external vocoder), and four PIO pins. PIO1 at reset picks the HPI style.
- Start-up (high, datasheet): after each reset the host must send exactly 1024 words (2048 bytes) of boot code over the HPI. The chip then loads its firmware from its own flash and answers `84 A9 61 00 02 20 17 01` (`17 00`: reset done, no firmware running). The DMR and dPMR boot codes differ.
- Codec (medium): the module's TLV320AIC3204 is the SCT3258's audio codec (the datasheet's design; the packet set has codec select and codec I2C address fields). So voice is coded and decoded on the module. How the module's audio meets the main board's speaker and microphone is not known (row 38).
- RF (not known): the module's BK4819 is the likely receiver and low-level transmitter. Who sets its frequency and power, the SCT3258 (the packet set has SPI and I2C pass-through fields) or the main MCU (the stock writes a BK4819 at PB13), is not known (rows 16, 57).

## How the main MCU talks to it

The stock drives the SCT3258's HPI by bit-banging GPIOs. dmr-trace and apps-trace found no bus because none of it uses a peripheral.

| Line | Pin | Stock evidence | Confidence |
|---|---|---|---|
| D7-D4 | PH12-PH9 | byte write `0x0808F224`, byte read `0x0808F2A4` | high |
| D3-D0 | PC12-PC9 | the same two (GPIOH minus 0x1400 is GPIOC); turnaround `0x0808F2C0` | high |
| select (HCSN) | PH15 | low for every access, `0x0808EF54`, `0x0808F088` | high |
| read/write (HWRN, Motorola style) | PI0 | low in the writes, high in the read | medium-high |
| data strobe (HRDN) | PG11 | pulsed low once per byte, both ways | medium-high |
| output status (HOBIB) | PH14 | read by `0x0808F0DC` before reading bytes | medium |
| reset (RSTN) | PI10 | high, low, high with delays in start-up `0x0808EFE0` | medium |
| not known | PF10 high; PC7, PG6, PG7 low | the same start-up | low |
| module present | PI9 | read at boot (apps-trace) | high |

- Framing (high: the stock's packets and the datasheet agree): 3 start bytes `84 A9 61`, 2-byte length of the fields, a type byte (bit 7 vocoder bypass, bit 6 codec bypass, bit 5 read, bit 4 far end, bits 3-0: 0 control, 3 dPMR, 4 program, 5 DMR), then fields (an id byte and its data), an optional parity pair, padded to an even count. Every packet is answered: the reply echoes the last field's id and `00`.
- The stock's sender `0x0807E112` writes the 6-byte header, then the padded fields, through `0x0808EF54`.
- Who starts (medium): the host writes whenever it needs to; it reads only when HOBIB shows the chip has data, polled in `0x08080128`. No interrupt on PH14 was found. The poll rate is not known.
- Boot code (high): `0x08080128` sends the 2048-byte block at `0x080EBB98`, as stored or with two or three bytes changed (offsets 0x34C, 0x352, 0x45C, 0x45D), picked by a state byte at `0x2405FAD5` (0-3). What each of the four forms selects is not known (row 56). The same 2048 bytes are in every vendor update file on hand (PMR-171, Q900, TBR-119, the stick original), each at its own offset: checked by content.
- The AT-style server (low): its replies still go to USART1 (dmr-trace), and its receive header template (`0x0807E0A8`) starts with the packet's start bytes. What feeds it is still not known; our firmware doesn't need it.

## The stock's packets, and the fields DMR needs

Field names are from the CT3258 packet document. The SCT3258's own packet document wasn't found, so each id is checked against the stock where possible.

| Packet or field | Dir | What it does | Source | Conf. |
|---|---|---|---|---|
| `84 A9 61 00 06 05` 0x79 + 5 bytes | host to module | DMR call option, sent by `0x080733D2` at DMR start; length matches the CT3258 table | stock rodata | medium |
| `84 A9 61 00 02 05` 0x19 `00` | host to module | carrier ready (a control field in the CT3258 table, sent here as type 5), from `0x0808E9D8` | stock rodata | medium-low |
| `84 A9 61 00 03 00` 0xFF + 2 bytes | host out | a value worked out from the frequency; sent by `0x0807F728` through `0x0807E96C`, which checks what looks like the USB state: maybe not to the module | stock | low |
| `84 A9 61 00 02 20 17 01` | module to host | boot done | datasheet | high |
| colour code 0x77, call slot 0x6F, group id 0x36, called id 0x50, own id 0x51, full LC 0x76 (call type) | both | channel and call set-up | CT3258 doc | medium |
| call start 0x78, call stop 0x21, new event 0x1B, call match 0x27, slot found 0x7F | both | key-up, unkey and call events | CT3258 doc | medium |
| RSSI and squelch 0x6C, data frames 0x43, mic and speaker gain 0x68, 0x69 | both | receive status, text messages, levels | CT3258 doc | medium |
| version queries 0x30-0x33 | read | product, hardware, software, customer id | CT3258 doc | medium |

Which of these fields the stock sends, and in what order, is not decoded: its field wrappers (`0x0807E45C` to `0x0807E5A0`, field lengths 2, 4 and 5, one id 0xFA) were not read in this job's budget. Frequency and TX power are not SCT3258 fields: they belong to the RF side (row 57).

## Audio, RF and key-up on the main board

- Audio (not known): PB9 and PB12 are a complementary pair the stack drives (dmr-trace); their role, and where the module's speaker and microphone audio join the main board, are not known (row 38).
- RF: receive comes in on the module's u.FL "RX"; transmit leaves on a u.FL lead to `P3`, "DMR TX". How `P3` reaches the filters and PA, and at what level, is not known (row 10).
- Key-up (not known): what the stock switches on the main board at a DMR key-up (TX relays, PA supply, expander bits) was not traced. It takes a TX sitting on the stock with the module on (row 10).

## What DMR on OpenPMR does first

As the stock does (app series item 9: behind the module check), plus control from a phone or laptop:
- On boot, PI9 high: reset the module, send the boot block, wait for `17 01`, read the versions, set the channel. With PI9 low, or no boot block stored, DMR is off and the DMR screen says why.
- DMR simplex and repeater channels: colour code, slot, talk group or private call, own id; receive shows the caller's id, talk group, slot and RSSI; text messages in and out.
- From the phone or laptop over the link protocol: read and set the DMR channel fields, contacts and talk groups; see calls as they come in; send and read texts. A key-up from the app is a TX like any other and follows every TX rule below.

## The parts

1. `firmware/dmr/` (host tested, no hardware calls): packet build and parse with parity, the field table, the call state machine (reset, boot, configure, idle, receive, transmit), reply checks and time-outs. Tests use the datasheet's boot reply and the stock's packet bytes above as vectors.
2. Port glue in the fork: the HPI on the pins above, reset, HOBIB polling from the main loop, the PI9 check; audio switching once row 38 is settled.
3. The boot block: it's the vendor's code, stock material, so it never goes in our repository, image or releases. A host tool (Python, and the web app) finds the 2048 bytes in your own vendor update file by their SHA-256, and sends them over the link protocol; the radio keeps them as a record in our config store (sectors 10-11), never in sectors 0, 14 or 15.
4. Records: DMR fields in our channel records (store in sectors 12-13), a contact list and talk group lists; the import of the stock's DMR fields from sector 14 (`docs/reports/calib-format.md`: two u32 ids at 0x1C630 and 0x1C634, which is which not known).
5. Link protocol: DMR channel get and set, contacts, call events, texts, module status.
6. The DMR tile in the app series and the DMR screen on the radio.

## TX: every protection and the TX range

- A DMR key-up goes through the same TX gate as every other mode (`firmware/txpolicy`): the TX lock setting, the TX range (regional, filters, wide open) checked against the channel's TX frequency, the watt limit, the SWR trip and every other protection. Only after the gate passes does our code send call start to the module; any trip sends call stop and unkeys the main board in the same pass.
- The frequency the module transmits on and the one the gate checked must be the same: our code sets both from one channel record and reads the module's back before keying, once row 57 says how.
- Until rows 10 and 57 are settled, DMR TX is compiled out; receive can ship first.
- Whether the SCT3258 can send on its own (automatic acknowledgements, for example) and whether the main board's TX path is the only way its output reaches the antenna is not known (row 10). If it can, our code turns those features off at configure time.

## Jobs, in order

| # | Job | Size | Needs | Settles |
|---|---|---|---|---|
| 1 | `dmr-proto`: `firmware/dmr/` framing, field table, state machine, host tests | M | no device | |
| 2 | `dmr-static-2`: decode the stock's field wrappers and call flow, the boot block's four forms, the DMR key-up and audio switching | M | no device | rows 10, 38, 56, 57 in part |
| 3 | `dmr-bootblock`: host tool to find the block by hash, link message, config store record | S | no device | |
| 4 | `dmr-sitting`: stock with the module on, receive only; SWD halts at `0x0807E112` and `0x08080128` to log every packet; PI9, PB9, PB12, PC7, PG6, PG7, PF10 in FM and DMR; a DMR signal to receive if one is near | M | the owner at the radio, flash OK and a tested restore | rows 16, 28, 38, 55, 56, 57 |
| 5 | `dmr-hpi`: fork glue, boot, versions read on our image | M | flash OK, no TX | row 55 |
| 6 | `dmr-rx`: receive calls, caller id, audio | M | the owner, a DMR signal | |
| 7 | `dmr-app`: link messages, the DMR tile, channel and contact editors | M | no device | |
| 8 | `dmr-tx-sitting`: stock DMR key-up at the lowest power into the antenna; expander caches and GPIO outputs keyed and unkeyed; `P3` | S | the owner there, each key-up OK'd | row 10 |
| 9 | `dmr-tx`: our key-up through the TX gate | M | the owner for each key-up | |
| 10 | `dmr-sms`: texts both ways | S | the owner, a second DMR radio | |

## The other modes in item 71

- dPMR: the SCT3258 does dPMR Tier 1 and 2 with its own boot code; once DMR works it is a mode switch and a boot code choice.
- D-STAR, Fusion (C4FM), P25 and NXDN: not in the SCT3258 datasheet's list of modes. Whether its vocoder can be used alone, through the packet set's vocoder fields, is not known. These stay on the open path in `docs/coverage.md` (a modem in our own DSP and an open vocoder).
