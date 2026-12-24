# spectrum-trace: WFM, CAT 0x39, 0x44, 0x04, 0x2C and RADIO

Brief: `docs/briefs/spectrum-trace.md`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small scripts in the job's own analysis folder; fork read only (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build, no code changed. Written 29 Nov 2026 UTC. `ts` is the stock state struct `0x2405d3a0`; d0, d1 the first data bytes (`ts+0x51a`, `+0x51b`). The CAT dispatcher is `0x08057b34` (tbh on the command `ts+0x517`, 0-0x67).

## Commits
`084136b` `docs/stock-firmware.md` (CAT 0x39, 0x44, 0x04, 0x2C sub-bullets, the MODE long press, the RADIO row); `449eaf1` this report; then this report's checks update.

## 1. WFM (high)
- The flag is UHSDR's `FLAGS2_FM_MODE_DEVIATION_5KHZ` (bit 1 of `ts+0x1e6`; getter `0x08046d2c`, setter `0x080479d0`).
- MODE long press: `0x080479fc`, a switch on a mode group that flips one setting per group (`ts+0x1f5`, `ts+0x281`, the deviation flag), i.e. the manual's USB/LSB, CWR/CWL, NFM/WFM. The FM case reads the flag, inverts it and sets it: no band, frequency or filter test. With `ts+0x5d3` set the switch is skipped (field unknown).
- The only other setter call is the mode-set path (`0x08054f28`, CAT and channel recall), which sets it from the requested mode, also with no band test.
- So WFM is offered on every band; nothing needs doing where it "isn't offered". It is still the 5 kHz deviation setting, not broadcast FM (rx-dsp).

## 2. Start path after a reset
Not traced (budget). bw-cat-trace's inference stands (low): CW and SSB path 4, AM 66, FM 1.

## 3. CAT 0x39 (high unless marked)
- Request: `0x0804d338`, reads no data byte. One frame per request: no on/off, no rate, no stream; the PC sets the rate by polling. No other caller sends spectrum frames.
- Source: a 512-float array at `0x24010fe0`, right after UHSDR's `FFT_AVGData` in the spectrum struct (base `0x2400dfe0`, 1024-point FFT, `USE_FFT_1024` layout: ring, samples, mag at +0x2000, avg at +0x2800). Filled by the spectrum state machine (`0x0803f33e`, UHSDR's `UiSpectrum_CalculateDisplay`). Each value is rounded to a byte, so it is display-scaled (pixel height or dB steps; which one, medium-low). Span: the display span (IQ rate over magnify), not read from the frame.
- Port chosen by the input-port byte `0x2400dd1c` (cat-trace: 0 USB CDC, 1 USART1):
  - USB (and other ports): A5 A5 A5 A5, LEN 0, 0x39, 512 bytes, 2 bytes never written (stale), no CRC: 520 bytes (send length 0x204 + 4).
  - USART1: 7E 7E 7E 7E, then 80 bytes, sample i = round(v[floor(i x 512 / 80)]) (picking, no averaging): 84 bytes, by DMA.
- Ours: 0x39 calls `spectrum_enable(true)` and sends nothing; the parser expects 7E frames of 160 (V1) or 80 (V2) bytes. Mismatch: the stock sends one frame per request, 512 points on USB, 80 on USART1.

## 4. CAT 0x44 and 0x04 (high)
- 0x44 (`0x0804e0d4`): n = clamp(d0<<8 | d1, 0, 999); reply LEN 0x1d, cmd 0x44, 26 data bytes: n (BE), 4 bytes, a 4-byte value, a 4-byte value (written by `0x0803bb84`, likely BE; likely RX and TX frequency, medium), 8 bytes, a 16-bit value (BE), 2 bytes, all from channel n's RAM record (`0x2401773c` + 0x74 n, offsets 0x70-0x89). Field meanings beyond the order: unknown. Ours: no reply.
- 0x04 (`0x080528b8`): only when `ts+0x64` bit 0 (the broadcast FM radio on): redraw, then reply cmd 02, 2 data bytes, the radio frequency `ts+0x8c` (BE, 10 kHz units, e.g. 9380). Otherwise nothing; never an echo. Ours: no-op (matches when the radio is off).

## 5. CAT 0x2C, 0x55-0x64 save
- 0x2C (TX side): when d0 equals the power range `ts+0x128`, the lock `ts+0x5d` is clear and the TX check `0x0804ee70` passes, `0x08056c1c` steps the range by one through `0x0804e1bc` (0 to the item's count - 1, wrapping; medium) and applies it with `0x0804caec(ts+0xab, range)`. Any other d0: nothing. Reply: echo. So 0x2C is "toggle from this range", not "set range".
- 0x55-0x64 save: not traced (budget). Unknown whether a later save writes them.

## 6. RADIO and MESSAGE
- RADIO (high on the chip family, medium on the exact part): a separate broadcast FM chip, written 8 bytes at a time from a register shadow at `0x2405d1fc` (registers 02h-05h) through `0x0806b450`, a two-wire bus bit-banged on GPIOH (`0x58021c00`). The shadow's bits match the RDA5807 family: TUNE bit 4 of register 03h, BAND bits 3:2 (87, 76 or 65 MHz bases), SPACE bits 1:0 (100 or 50 kHz), volume in the low nibble of 05h. Tuning `0x0806b560`, volume `0x0806b4b8(ts+0xa0)`, 0-15.
- Range and step: `0x08052908` steps `ts+0x8c` by 10 between 8800 and 10800 (88.0-108.0 MHz, 100 kHz). The pins on port H: not read.
- MESSAGE: not traced (budget).

## Lines for later jobs
- rx-config: MODE long press in FM flips the 5 kHz deviation flag on every band, no band test; keep it a plain toggle beside the CW and SSB sideband flips.
- cw-cat: 0x2C steps the power range when d0 equals the current one (else nothing, echo); 0x44 replies 26 bytes from a channel record (number clamped 0-999); 0x04 replies cmd 02 with the broadcast FM frequency only while the radio is on, else nothing.
- spectrum job: 0x39 sends one frame per request (no stream): on USB A5x4, 00, 39, 512 bytes from the 512-bin display spectrum rounded to bytes, 2 pad bytes, no CRC; on USART1 7Ex4 and 80 evenly picked bytes; drop `spectrum_enable`.

## Device run would confirm
1. Send 0x39 on USB and count 520 bytes; on USART1 count 84. 2. Long press MODE in FM on HF and on 2 m: NFM/WFM flips on both. 3. 0x04 with RADIO open returns the shown frequency. 4. 0x44 for a stored channel against the channel screen.

## Checks
`make -C firmware check test` on 449eaf1: exit 0; cat, txpolicy, calib, rfpath, keys, spipll, eepromcal, bk4819, exp4, tune passed or ok with 0 failures; si5351 and flash store skipped (no fork in this worktree), as before. This job changed docs only.

## Next
Trace the start path after a settings reset (find the settings-reset routine and what it writes to `ts+0x10e` and `ts+0xdc`), the 0x55-0x64 save (callers of `0x08049010`'s store targets in the save routines), MESSAGE (the main menu's icon-index switch) and RADIO's port H pins (`0x0806b450`'s calls to `0x0805da34`, `0x0805da88`).
