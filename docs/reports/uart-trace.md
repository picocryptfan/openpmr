# uart-trace: what each of the stock's serial ports carries

Brief: `docs/briefs/uart-trace.md`. Image: the SWD backup from 0x20000, linked at 0x08020000; addresses are in that image. State block: `S` = 0x2405D3A0. No code changed, nothing built, no device.

## Commits
- `d810599` report (first push); then `docs/stock-firmware.md` § 4 serial ports and this file's update in the commits after it.

## Port table
| Port | Pins | Set-up (init) | Receive | Carries | CAT no. | Confidence |
|---|---|---|---|---|---|---|
| USB-C CDC | PA11/PA12 | - | USB packets, 520-byte scan buffer 0x2400DD24 | CAT: A5 frames and 5-byte commands | 0 | high (cat-trace) |
| USART1 | PB6 TX, PB7 RX | 115200 8N1, TX+RX (0x08093D44) | DMA, 224 bytes at 0x30007420, idle-line event | Bluetooth module: AT set-up at boot, then CAT data | 1 | high |
| UART7 | PF7 TX, PF6 RX | 9600 8N1, TX+RX, overrun detection off, IRQ 82 (0x08093E60) | DMA, 100 bytes, re-armed after each idle event | CAT: A5 frames and 5-byte commands | 2 | set-up high; RS-232 connector medium |
| Ethernet | RMII, LAN8720 | - | TCP | CAT, parser 0x08094DB0 | 3 | medium |
| USART3 | PD8 TX, PD9 RX | 115200 8N1, TX+RX (0x08093DE0) | DMA, 512 bytes at 0x240791AC, idle event | CAT A5 frames; 5-byte commands parsed but never answered | 4 | port high; which connector low |
| USART2 | PA3 RX only | 9600 8N1 RX; 115200 for a cellular module (0x08093D94) | DMA, 250 bytes at 0x30007320, copied to a 250-byte line buffer | GPS NMEA in | none | high |
| UART4 | PH13 TX only | 9600 8N1 TX; 115200 likewise (0x08093E34) | - | commands to the GPS module | none | high |

- Bauds are fixed: each init takes its baud in r0 from a `mov.w` at the call (0x0802FD8C, 0x0802FDA0, 0x0802FDA8, 0x0805DF8A, 0x0805FF44, 0x0805FF64, 0x0805FFF8, 0x08060000); no other UART init exists (callers of HAL_UART_Init 0x0802CAC8 are the five inits only), and no other baud constant is loaded near them.
- Each init sets CR1 IDLEIE and CR3 EIE, then starts a DMA receive (0x0802B810) with the buffer and size above; the shared receive-event handler (0x08094740 onwards) stops DMA, takes `size - NDTR` bytes and re-arms.
- USART6 and the OVI40 leftovers: the stock never sets up USART6, UART5, UART8 or LPUART1 (their bases appear only in the HAL clock switch 0x0802BC7C). The fork's UHSDR tree has a USART6_RX pin in `basesw/ovi40/Src/gpio.c` and a debug USART1 in `hardware/uhsdr_board.c` (mcHF F4 code); none of the stock's five is a UHSDR leftover. High.
- cat-trace put USART2 on port 4: wrong, USART2's handler (0x08094C38-0x08094D64) never writes the port byte; port 4 is set only by the USART3 paths (0x08094570, 0x08094BA0, 0x08094BCA). High.

## CAT links (A5 frames and 5-byte commands)
- Two protocols. Besides the A5 frames, a byte ring at 0x2400D9AC (push 0x0803A33C) feeds a parser at 0x0803A790 that switches on 0x00-0x16 and compares 0x42, 0x81, 0x88, 0xA7, 0xBD, 0xE7, 0xF7: Yaesu FT-817 style 5-byte commands (0x08 keys through the PTT function, 0x88 unkeys). Medium-high.
- Routing on UART7 and USART3: a burst of 1 byte, or a burst whose length is a multiple of 5, goes to the 5-byte ring; any other length goes byte by byte into the USB scan buffer 0x2400DD24 (0x0803B8BC) and the same A5 scanner as USB. So an A5 frame with LEN 5, 10 or 15 arriving in one burst is taken for 5-byte commands (medium: from the length test, not run).
- Same frames and replies as USB on UART7 and USART3 (same buffer, same scanner, same CRC); the reply goes through 0x0803B948 by port: 0 USB 0x0803A3B0, 1 USART1 0x080950B8, 2 UART7 0x0809428C, 3 TCP 0x0806B018, 4 USART3 0x080942A4. High.
- Reply port: one byte 0x2400DD1C. On UART7 and USART3 it is set by every burst, valid or not; on USART1 after a good frame or a 5-byte byte. 5-byte replies (0x0803A768) go only to ports 0, 1 and 2; on 3 and 4 they are dropped. High.
- Both serial CAT links run only while `S`+0x454 is non-zero (one test at 0x08094A22 and 0x08094B2A); which setting that is: unknown.
- USART1 (Bluetooth) has its own A5 parser (cat-trace). Its special frames: 04 00 00 calls 0x08094308, the PTT-on function (it returns early if `S`+0x1E1 bit 3 is set, then keys; the 5-byte 0x08 and the A5 PTT commands call it too); 04 00 01 calls 0x08094370, PTT off. So these are the Bluetooth microphone's PTT press and release. Medium-high.
- No mode switch or handshake on the RS-232 side: bytes in, frames out.

## GPS
- Boot probe 0x0805FF7C: UART4/USART2 at 9600, sends `$PCAS03,1,0,...*03` five times 50 ms apart (CASIC sentence-rate command: GGA on, all others off), then looks up to five times for a reply (0x0805FEFC: more than 5 bytes waiting and `$G` among them). Found: module type 2 at `S`+0x59D.
- Not found: both ports to 115200, 500 ms, `AT` twice. `OK` means type 1: a Quectel GSM+GNSS module (`AT+QGNSSC?`/`=1`, then polled with `AT+QGNSSRD="NMEA/RMC"`, `"NMEA/GGA"`, `"NMEA/VTG"`). No reply: type 0, "The GPS module was not detected". High.
- Type 1 also does APRS-IS over the cellular link: `AT+CPIN?`, `AT+CREG?`, `AT+QIOPEN="TCP"` to a fixed APRS-IS server on port 14580, login `user %s pass %s ver Q900 0.0.1 filter m/500`, position packets `%s-%s>APRS,TCPIP*:!` (0x08030E2C-0x08031010). High for the strings, medium for when it runs.
- Sentences: `$GNGGA` (0x080603F0, 0x08060540), `$GNVTG` (0x080604A4), `GNRMC` (0x08060184); talker GN only, no `$GP` string. Fields kept: not traced; GGA gives UTC time, position, altitude; RMC and VTG speed and course (menu 3 shows these). With the CASIC module only GGA is switched on, so where menu 3's speed and heading come from is unknown (low).
- PPS: no pin traced here; pin-map's PB5 (EXTI 5 rising, resets a timer counter) is the candidate. Low.
- Pass-through: after each USART2 burst, if `S`+0x5E2 is set and the module is type 2, the burst goes to 0x0803A768, the 5-byte reply sender, so out on USB, Bluetooth or UART7, whichever sent the last CAT bytes (USB after power-on). That `S`+0x5E2 is GPS_TRANS is a guess (medium-low); the length sent is not set at the call (low).

## Bluetooth
- USART1 at 115200; set-up 0x0805DF88, called from the same start-up callers as the GPS probe (0x0804E910, 0x0806D88C and others). Probe `AT+QV`, `AT+TD`, `AT+TM`; `AT+CA30`, `AT+BG0`; the name is `<model>-BT` from a table keyed by the model string (Q900, AILUNCE, QR20, TBR-119, PMR-119, SJR-188, PMR-171, MX-1000), sent as `AT+BD<name>` and `AT+BM<name>`; BLE GATT service FFF0 with characteristics FFF1 and FFF2 (`AT+UUFFF0`, `AT+U1FFF1`, `AT+U2FFF2`, checked by `AT+T6`/`T7`/`T8`). A second module family gets `AT+NAME<name>`/`AT+NAMA<name>`, `AT+CALEN1`, `AT+SING`, `AT+MICVL5`, a `AT+BAUD` check and `AT+BAUD8`. Both: `AT+VOLUME`, `AT+VOLUME5`/`15`, `AT+RST`; "The BT module was not detected". High for the strings, medium for the two-family reading (`BD`/`BM` classic and BLE names: guess).
- No pairing PIN command among the set-up strings. BLE: yes (the FFF0 service; the QRadioBLE app). Audio: not over the UART and not over SAI (audio-sai: no SAI handle is set up), and the module takes volume and mic-level commands, so it carries audio as analog into the radio's audio path. Medium-low.

## Network (one paragraph)
PHY LAN8720 (link strings at 0x08065958), RMII pins in pin-map, PE3 likely its reset (pin-map), MDIO address not traced. No lwIP or other stack name strings; debug strings are GBK Chinese ("TCP port: %d", "TCP connection state: %s", 0x0806B368). 8081 (0x1F91) is loaded as an immediate at 0x0806A660 and 0x0806A77A in the network code, so hardware-reference's 8081 holds (medium-high); a `TCP_PORT` setting string (0x0805340C) suggests it can be changed. CAT comes in on port 3 (0x08094DB0) and goes out through 0x0806B018.

## What our firmware needs for CAT on RS-232 and Bluetooth (for the next job, whole)
1. A port id on every frame: per-port receive state for USB, UART7, USART1 (and later TCP), and the reply sent on the frame's own port, not a global last-port byte; this also fixes the stock's split-packet loss.
2. UART7 on PF6/PF7, 9600 8N1 to match the stock (a baud setting is ours to add), DMA receive with idle-line events into a ring, feeding the same `firmware/cat` parser as USB. Confirm it is the RS-232 connector first (device step 1).
3. USART1 on PB6/PB7, 115200 8N1, with a module set-up at boot: probe, name `<model>-BT` from the model table (TBR-119 and Q900 entries exist), the FFF0/FFF1/FFF2 BLE service, volume; a "not detected" state when it doesn't answer.
4. The Bluetooth PTT frames 04 00 00 and 04 00 01 as PTT press and release, through the same TX policy as every other key (bound by filters and PA, TX lock setting).
5. Decide on 5-byte FT-817 commands (Hamlib FT-817 model); if kept, tell them from A5 frames by the A5 sync, not by burst length.
6. Pins and bauds in the per-model, per-board tables, never hard-coded.
7. Leave USART3 alone until its connector is known.

## What a device run would confirm
1. With a USB-serial adapter at 9600 on the RS-232 jack, an A5 status request (0x0B) gets a reply: UART7 is RS-232. The same at 115200 finds USART3's connector.
2. The Bluetooth name shown by a phone scan, and the FFF0 service in a BLE scan.
3. `S`+0x59D after boot (GPS module type) and `S`+0x5E2 flipping with SET › GPS_TRANS, read over SWD.
4. A 1 Hz pulse on PB5 with a GPS fix.
5. TCP 8081 open on the network port.

## Checks
- `make -C firmware check test` on `c18e512`: exit 0; cat + channel_manager, txpolicy, calib, expander, rfpath, keys, spipll, eepromcal, bk4819, exp4, tune all pass; si5351 skipped (no fork in this worktree, as before). Later commits are docs only.
- Query helper and logs (local, outside the repositories): `~/Work/pmr171-ana-uart-scripts/q.sh`, `~/Work/pmr171-ana/uart-trace-logs/`.

## Next
Trace the GGA/RMC/VTG field use (0x080603F0, 0x08060184, 0x080604A4) and the detection string at 0x08060050; tie `S`+0x454 and `S`+0x5E2 to their menu items (table code 0x080919FA); the MDIO address in 0x08065958; the network CAT parser 0x08094DB0; then device steps 1-5.
