# apps-trace: what each stock app is and what it drives

> Correction, 9 Dec 2026 (dmr-1, dmr-static-2): the DMR row's "bus and chip (unknown)" and "none of the five UARTs" are settled: the stack reaches the module's SCT3258 through its 8-bit host port, bit-banged on GPIOs (PH9-PH12, PC9-PC12, PH15, PI0, PG11, PH14, PI10), not a UART. See `docs/dmr-design.md`. The text below is kept as written.

Static reading of the V3.7.2 app image (SWD backup from 0x20000, linked at 0x08020000), `tools/stock-ana.sh` with small capstone helpers outside the repository (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build, no code changed. Brief: `docs/briefs/apps-trace.md`.

## Commits
- `24980b2` `docs/stock-firmware.md`: application list, scanning, HFSS and DMR rows, gaps 4 and 5.
- `89b4745` and the next commit: this report.

## Apps
The image's icon list (strings and icon table, high): DMR, A-CALL, DIR, NETWORK, FHSS, MESSAGE, MUSIC, VSWR, APRS, RADIO, SET, ABOUT. Each screen is an emWin dialog: one table of 101 widget entries split by frame entries, each frame with its own callback.

| App | What it is | Hardware | Confidence |
|---|---|---|---|
| DMR | working stack, if the module is found (below) | module found on PI9; bus unknown | detect high, bus unknown |
| A-CALL | working: four texts, four enables, COUNT, DELAY | radio's CW/RTTY transmit | high (screen table) |
| Q-CHAT | not in the image: no icon, screen or text | - | high |
| FHSS (HFSS) | working: hops through stored channels (below) | a hardware timer, GPS | medium |
| MESSAGE | icon only: no screen table of its own; what the icon opens is not traced | - | medium-low |
| APRS | APRS-IS over the cellular module, not on air: callsign, SSID, passcode, data text, SEND, AUTO with an interval, time, status, a message line | Quectel module on USART2/UART4 at 115200 (uart-trace) | medium-high |
| LoRa | not in the image | - | high |
| ALE | not in the image | - | high |
| Doppler | not in the image | - | high |
| Not in the manual's list | DIR (GPS and attitude screen), NETWORK (manual §5), RADIO (broadcast FM receive with its own volume) | GPS, LAN8720, receive chain | medium |

## DMR
- Detection (high): at boot 0x080730B0 reads PI9 (GPIOI pin 9, also an EXTI input in pin-map). High, or a flag in the settings block already set, starts the stack (init 0x080735C8, nine set-up calls) and sets that flag; otherwise a popup shows "DMR NOT Detected!" and the stack is not started. Whether the flag is saved across power-offs: unknown.
- The stack (high for its contents): DMR and dPMR call handling with an AT-style command set of 31 commands in a name-to-handler table (IDs, group IDs, colour codes, slot, TDMA, CTCSS, squelch, TX power, talkaround, scan, SMS send and read, BER and wave tests, register and SDK access), status reports for analog, DMR and dPMR transmit and receive, and a vocoder-type field naming AMBE-family and other vocoders. Who sends it the commands (a module, the PC, or the stack itself): unknown.
- Bus and chip (unknown): the stack's code (0x0806E000-0x0807D000) loads no peripheral address; it reaches hardware through functions not traced. None of the five UARTs uart-trace found is a DMR port. The fourth SPI2 device (select PD6) is driven from code near the BK4819 and GPS code, not from the stack within two call levels. No known DMR baseband name (HR_C5000/C6000 or similar) is in the strings.
- Absent module: popup, no stack, the DMR screen still opens (its table is always built; low).

## HFSS (FHSS in the image)
- Screen (high, callback 0x08091F2C): Frequency Hopping on/off, Hop Count 0-1000, Encryption on/off, Secret Key (a number, no range set on screen), OWN ID and Target ID 1-255.
- Rate (medium): the rate setter clamps Hop Count to 1-1000 and sets a hardware timer's period from it, so it is hops per second; the period is worked out there only for counts up to 15, and larger counts take a path not traced.
- Pattern (medium): each timer step takes the next stored memory channel in order and tunes to its frequency and mode, wrapping after Hop Count channels. So the pattern is the user's channel list, not a generator: no seed, key or ID enters the step. It runs only when hopping is on, a GPS-ready flag is set and a sync flag is set.
- GPS sync (medium-low): a small function zeroes the hop index and sets the sync flag; what calls it is not traced. pin-map's PB5 rising-edge interrupt (resets a timer counter) is the candidate for the GPS pulse.
- Encryption, Secret Key, OWN ID, Target ID: stored by the screen; no reader traced, so whether they change anything is unknown (the manual says not supported).

## Scanning
No memory, band or range scan (medium): the image's seven scan texts are the VSWR sweep and the DMR stack's channel-scan command and its reports. A scan with no text at all can't be ruled out statically.

## What each app needs from our firmware (for the roadmap)
- DMR: first find the module's bus and chip (photo, device read); then a driver for it, the detect on PI9, and the DMR settings screen.
- A-CALL: CW and RTTY keyers from text, repeat count and delay.
- FHSS: hop list from the channel memory, a hop timer, GPS pulse sync, and a hop set that isn't just the channel order (an improvement); a real key if the owner wants one.
- APRS: cellular module set-up and APRS-IS (as stock); on-air APRS (AFSK and AX.25) would be new, not a port.
- MESSAGE, Q-CHAT, LoRa, ALE, Doppler: nothing to port; each is new work if wanted. LoRa needs a radio chip the board isn't known to carry.
- DIR, NETWORK, RADIO: GPS and attitude screen, the LAN path, broadcast FM receive.

## What a device run would confirm
1. PI9's level with and without the DMR module, and what the module board connects to.
2. A logic probe on PB5 against the hop index reset, with GPS fitted.
3. What the MESSAGE icon opens.
4. Hop rate above 15 per second on air.

## Checks
- `make -C firmware check test` on `89b4745`: exit 0; calib, keys, spipll, eepromcal, tune ok (0 failures); si5351 skipped (no fork in this worktree). Unchanged: this job changes docs only.

## Next
Trace the DMR stack's lowest calls (from 0x08071AD8 and 0x08071CB4 down) to the HAL to name its bus; find the caller of the hop-sync function; find readers of the FHSS key fields.
