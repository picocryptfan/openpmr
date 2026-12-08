# Stock PMR-171 firmware: what it does

Checklist for the UI, menu and feature jobs. Sources: User Manual V2.1 (Jan 2026), the network remote guide published with V3.7.7, the firmware release history (to V3.4.0 by version label, later entries by date), and strings of the V3.7.6 and V3.7.7 images. Page refs (p. N) are PDF pages of the manual. "UHSDR" is the matching item in `uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c`, or none. Owner's decision (27 Nov 2026): emulate this, then improve it. The manual is thin and partly machine-translated; where it is unclear, see Gaps.

## 1. Controls and display

Short press is about 0.5 s, long press about 2 s (p. 5). Panel: VHF/UHF antenna (74-520 MHz), tactical headphone jack, GPS antenna, HF antenna (100 kHz-74 MHz), keypad, encoder, function keys, mic jack, LCD (p. 5).

| Key | Short | Long |
|---|---|---|
| Power | cycle SWR / ALC / mic-audio meters | power on / off (hold 3 s) |
| BAND | band list | CW settings |
| SPLIT | split-frequency screen | FM CTCSS settings (T-CTSS, R-CTSS, lead-in rate and time) |
| AF | audio screen: volume, mic gain, compression, bass, treble | switches between frequency and channel-memory operation |
| RF | RF gain, IF gain, AGC, squelch, preamp | USB audio output format (USB or SDR) |
| R/X | RIT / XIT select | RIT / XIT offset screen (value x 20 Hz) |
| MODE | next mode | switch USB/LSB, NFM/WFM, CWR/CWL |
| TUNE | tuner on / off | start / stop tuning |
| A/B | swap VFO A and B | A = B |
| BW | digital filter bandwidth | spectrum span, reference level, refresh rate |
| NR | NB or NR on, then toggle | spectrum / waterfall / both / neither |
| DSP | NR, NB, PEAK thresholds | turn off NR / NB |
| PA | power adjust | jump between 5 W and 20 W ranges; high / low (L/H) |
| . | DMR settings (module fitted) | 5 W CW carrier for antenna checks; in DMR, BS / MS |
| D-pad | select / change value | up, down: fast frequency step |
| MENU | confirm | application menu / back |
| 0-9 | frequency entry; text entry in input screens | 1-4 (RTTY 1-5): send auto-call text |

Single-key actions that transmit or may (hold-trace, 30 Nov 2026; key tests tap, never hold these): `.` long, a 5 W CW carrier (manual); 1-4 long, auto-call text (manual); TUNE long, a tune carrier (medium); USB keyboard TAB in RTTY and ALT+F1-F5. Suspect: 3 and 5 long start a timed sequence that runs on every screen until the same press stops it (4 and 6 long step or stop it), traced to the handlers but not to a TX call; 1, 2, 7-9 and code 29 long not traced. In-app: the VSWR scan START and A-CALL send (`docs/reports/hold-trace.md`).

- Digital hand microphone (p. 6): A, B, C, D, P1-P4, UP, DWN, `*`, `#` repeat BAND, MODE, AF, RF, BW, MENU, left, right, up, down, TUNE and NR/spectrum.
- Encoder (p. 7): turn = left/right or down/up; short press selects a menu item; long press enters or leaves the menu.
- Battery voltage (battery-colour, SWD dump app, static; high for the code unless noted): one input, ADC1 channel 3 on PA6. No code found that tells DC-in from the battery or reads a charge state, and the image has no battery or charger text; whether DC-in reaches the radio through the same input is not known (the hardware's power path would settle it). `0x0804c2e4` draws the reading with one decimal and a colour taken from the low-voltage row (UHSDR's Low Power Shutdown, id 387, `ts+0x1d0`: bits 0-6 + 30 in 0.1 V, bit 7 on; the stock's default 60 is 9.0 V, off): red under the row's threshold + 0.50 V, orange under + 1.00 V, yellow under + 1.50 V, white above, whether the shut-off is on or not; while a shut-off is pending it blinks black every other draw. The shut-off (`0x08056816`-`0x0805686e`): with the row on and the reading under its threshold a flag is set, and in receive, after 60 s (6000 ticks) under it, `0x0805624c(1)` powers the radio down (the settings-save path); a transmission restarts the 60 s. With the row at its default (off) the stock has no shut-off voltage. Whether `0x0805624c` beeps or shows text first was not read. TX refusal: under 5.50 V (`0x080568b6`, cleared above 5.51 V at `0x08056912`) LOW_VOLTAGE, over 17.51 or 18.01 V by band HIGH_VOLTAGE (`0x0805688a`), as the TX protection row below.
- Main screen (p. 7): digital filter, waterfall, spectrum, VFO A/B, mode, SWR/AUD/ALC meter, S-meter (power when sending), secondary and main frequency, voltage, power level H/L, tuner state, compass, LoRa, GPS and Bluetooth icons, time, filter and spectrum widths, NR/NB, RIT/XIT.
- USB keyboard on the HUSB port (p. 27): F1 PA, F2 BAND, F3 BW, F4 RFG, F5 IFG, F6 MODE, F7 spectrum, F8 AF, F9/ENTER MENU short, F10 MENU long, TAB PTT in RTTY, ALT+F1-F5 auto-call 1-5, arrows. The input screens also take it.
- Text entry on the radio (p. 22, 27): phone-style multi-tap on 2-9, 0 space, `.` symbols, MODE deletes, long 1 cycles upper / lower / digits / symbols.
- Connectors (p. 9-10): charging jack 5.5x2.5 mm (16.8 V max, 3 A, original charger); battery bay; DC in 9-18 V, 6 A for full power; USB for firmware and peripherals (HUSB: keyboard, encoder wheel, stick); USB-C to PC (serial + sound card); headphone out; ACC (PTT out for amplifiers); RS232; 3.5 mm CW key jack (straight key, paddle, keyer); network port (the manual says "reserved", the V3.7.7 guide uses it).
- Power-off state is saved: frequency and mode return at power on (p. 18).

## 2. Modes, bands, VFO, memories, scanning

- Receive 100 kHz-2 GHz; transmit 160 m-70 cm amateur bands (p. 3). A 300-400 MHz transmit band (MARS) was added in 2024.
- Modes (p. 3, 13): LSB, USB, CW (CWL/CWR), AM, FM (NFM/WFM, WFM receive only), RTTY, FT8, DMR (optional). FT8 mode sets the radio for the sound-card data path; with no FT8 mode, set USB data output (p. 13).
- Convention: LSB below 7 MHz, USB above 14 MHz, FM above 28 MHz (p. 19).
- Frequency entry (p. 19): cursor with left / right, change digits with up / down, or type on the keypad (014270000 or 14.270000) and MENU.
- VFO: A and B, split with receive on the top line and transmit below (p. 12), RIT and XIT, a transmit frequency that can change while sending (Dec 2023 note).
- Repeaters (p. 21-22): split plus T-CTSS / R-CTSS tones.
- Channels (p. 22-23): long AF opens channel mode; long left/right makes the channel number red, MENU turns it green, up/down picks a channel; saving prompts for a name (RENAME). PC programming software reads and writes channels over the serial port (frequency in Hz, full digits, file save and open). Channels: 100, raised to 1000 in Nov 2024.
- Channel mode in the image (`docs/reports/chan-trace.md`, medium): storing the VFO copies the live state into the record in RAM; a CAT 0x40 write sets the number, both frequencies and modes, both tones and the name (or the DMR fields), recomputes split and band, and recalls the channel when it is the current one. Both reach flash only at the stock's next whole-block save of sector 14. CAT 0x41 sends the modes, frequencies, both tones and the name. With Factory Reset at YES a recall also loads record 0x40-0x4A. Rename, delete and the recall's own steps were not traced.
- Scanning: no frequency or memory scan is described, and none was found in the V3.7.6 image: its only scan texts are the VSWR sweep (menu 8) and the DMR stack's own channel-scan command (`docs/reports/apps-trace.md`, medium). There is a spectrum display. Doppler tracking is listed as a feature (p. 3) without any operating text, and the image has no trace of it.
- Tuner: built-in automatic 160-4 m (p. 3, 14). Press Power for the SWR meter, long TUNE to tune; T turns green on success, grey on failure. The tuner keeps one state byte (setup-trace-5, high for the code read): 0 bypassed, 1 switched in with a match stored for the band, 2 tuning. A tune step stores the relay pattern as the band's match (state 1) once the measured SWR is within 5 % above the config word at +0x262 (the VSWR-TUNER limit, medium); otherwise it clears the band's match and keeps tuning (state 2). The TUNE handler recalls a stored match (state 1), or bypasses and starts a tune. The per-band SWR trim applies only in state 1, in TX. Tuner job (static): a tune switches each of the 8 inductors in alone and keeps the one with the lowest SWR, then for each capacitor from the largest down adds capacitors one by one, keeping each that lowers the SWR, and stops at the first reading under VSWR-TUNER: at most about 44 readings (medium). Each reading waits 30 ms after the relays move, then averages 20 forward and reflected samples (high). When nothing gets under the limit, it either keeps the best set or bypasses, and in both cases writes the band's trim as the limit over the SWR, so the meter then shows the limit rather than the real SWR (medium-low); a match under the limit writes a trim of 1.0. The matches live in RAM only, 20 relay bits and a stored flag per band; nothing outside the tuner reads them, so they are not saved and are lost at power-off (medium). VSWR-TUNER is read only by the tuner, its menu row and the config load: no tune starts on its own when the SWR goes over it or any other setting found (medium). A separate on/off flag for the tuner, toggled from a key path, recalls the band's match when switched on outside TX (medium). The carrier (tuner-3, static): the tune runs inside the same keyed window as the VSWR scan. A key handler, when no app screen is open and the band's PA is the HF one, sets the scan flag and calls the scan's key helper: it saves the mode and power level, sets CW, steps the level down once when it is FULL, then calls the keyer. The keyer sets the scan's keyed flag, swaps in the scan's power level (unless that setting is 2) and keys through the PTT handler; with a non-zero argument and the HF PA it then runs the tune step, and unkeys and restores after it (high for the code; that this handler is long TUNE's: medium). Keying is refused in mode 4 and while a flag of unknown meaning is set (high for the code). The tune step has no timer of its own: it recalls a stored match at once, else measures until the SWR is under the limit or its search ends; the only waits found (200 ms to 1 s) are in a periodic routine that unkeys the scan (medium-low). The keyed flag is the byte that skips the SWR trip, and it is set for the whole tune, so the stock's SWR trip does not act during a tune (high for the code path, medium that every tune goes through it).
- Spectrum and waterfall (p. 14-15, 19): SPAN 1.5, 3, 6, 12, 24, 48 kHz; REF level; SPEED. Digital filter up to 4.8 kHz.
- Noise: NR or NB (not both), PEAK; manual advises NR with the filter at 4.8 kHz.

### Channel record

The 116-byte (0x74) record, from the V3.7.6 image (`docs/reports/chan-trace.md`). Writers and readers: the store-VFO routine `0x08050df0` (every field below 0x66), CAT 0x40 `0x08055d3c`, CAT 0x41 `0x0804e050`, CAT 0x44 `0x0804e0d4`. Offsets are from the record's start, sector-14 block + 0x24 + 0x74 n; `firmware/channel/channel_manager.h` counts from the block (record + 0x24). Little-endian. Conf.: high = a writer and a reader, or a writer and UHSDR's own field; medium = one; low = a guess.

| Offset | Size | Meaning | Values | Conf. |
|---|---|---|---|---|
| 0x00 | u16 | the record's own number (0x40 writes it) | 0-1000; 0x59 marks a filled work copy | medium |
| 0x02 | u8 | DMR channel | 1 when the mode is DMR, else 0 | high |
| 0x03 | 12 B | name, ASCII, NUL padded (0x41 sends it) | | high |
| 0x03-0x16 | 20 B | on a DMR channel set by 0x40 with more than 16 data bytes: cleared, then the DMR fields from the payload (order not traced) | | medium |
| 0x0F-0x17 | 9 B | unknown (0x44 sends 0x14-0x17) | | unknown |
| 0x18 | u32 | RX frequency | Hz | high |
| 0x1C | u32 | TX frequency | Hz | high |
| 0x20 | u8 | demodulator mode (the live mode byte) | 2 CW, 8 DMR | high |
| 0x21, 0x22 | u8 | RX mode, TX mode, in the CAT mode codes | | high |
| 0x23 | u8 | unknown | | unknown |
| 0x24 | u32 | flags, a copy of the live VFO flags | bit 7 split (0x40 sets it when TX differs from RX, clears it when equal) | high |
| 0x28 | u8 | DSP mode (NR or NB) when DSP is on, else 0 | | medium |
| 0x29 | u8 | RIT/XIT on | 0, 1 | medium |
| 0x2A, 0x2C | s16 | RIT, XIT offsets (0x44 sends 0x2C + 60) | -60..60 | medium |
| 0x2E-0x30 | u8 | three settings the 0x2E report also carries (one from a separate state block; two reported as 21-x and 31-x) | | low |
| 0x32 | u16 | receive filter path index | | medium |
| 0x34 | u32 | TX CTCSS index (UHSDR's tone generator select) | 0 off, 1-55 | high |
| 0x38 | u32 | RX CTCSS index (UHSDR's tone detector select) | 0 off, 1-55 | high |
| 0x3C | u8 | tone burst mode (UHSDR's) | | medium |
| 0x3E | u16 | the stock's own u16 beside the tones (DCS code: a guess) | | low |
| 0x40 | u8 | RF gain | | medium |
| 0x42 | u8 | FM squelch threshold | | medium |
| 0x41, 0x43-0x46 | u8 | five more live settings (one is an expander-pin setting, preamp or attenuator a guess) | | unknown |
| 0x47-0x4A | u8 | mic gain, compression, bass, treble | | medium |
| 0x4B | u8 | band index (0x40 recomputes it from the frequency) | | high |
| 0x4C-0x65 | 26 B | copy of the block's DMR defaults (0x1C62C-0x1C645), made only while they are valid; 0x50 and 0x54 are the two u32 DMR ids (own and call, order unknown), 0x5E default 0x50, 0x65 the valid flag; colour codes, slot, call format, group and encryption are among the bytes, not separated | | medium copy, unknown fields |
| 0x66-0x73 | 14 B | unknown (the save doesn't write them) | | unknown |

CTCSS index order: the stock's table (`0x080d8070`) is UHSDR's: 0 off, then 55 tones from 67.0 to 254.1 Hz, the 50 standard ones plus 150.0 (index 25), 213.8 (45), 221.3 (47), 237.1 (51) and 245.5 (53). Not in the record (none of the writers stores them): a power level, a step, a shift or offset other than TX minus RX, TX off or busy lock, a scan-skip bit, a CW side (CWL or CWR). Encryption keys: not in the record; where they live was not traced. Records 0-1000 are channels; 1001 is the work copy (`docs/reports/settings-trace-3.md`); the current channel number is the block's u16 at 0x20 (channel screens and 0x40 read it).

## 3. Menu settings

Long press MENU (or the encoder) for the application list (p. 16): 1 DMR, 2 A-CALL, 3 GPS/compass, 4 Q-CHAT, 5 HFSS, 6 MESSAGE (reserved), 7 MUSIC, 8 VSWR scan, 9 APRS (reserved), 10 SET, 11 ABOUT. The V3.7.6 image's icon list differs: DMR, A-CALL, DIR (GPS and attitude), NETWORK, FHSS, MESSAGE, MUSIC (Bluetooth), VSWR, APRS, RADIO (broadcast FM), SET, ABOUT (`docs/reports/apps-trace.md`). "Default" is blank where the manual gives none.

| Menu path | What it does | Options / range | Default | UHSDR |
|---|---|---|---|---|
| SET › KEY-LED | keypad backlight: expander row 1 (0x25) pin 14, on or off, dark while the screen sleeps (image, `docs/reports/key-light.md`) | on / off | off (code) | none |
| SET › OUT-BAND-EN | lets the frequency leave the region's bands (image: a flag bit; set, a band change or a channel recall keeps a frequency outside the HAM_AERA bands; clear, it is pulled back to the band's start + 3 kHz. The TX gate never reads it, so OUT-BAND still refuses TX there; medium) | on / off | ON (V3.7.x notes; no code default found) | Ours: Configuration › Region Lock (off by default) and Region; UHSDR's TX on Out-Of-Band Freq. lifts the TX gate instead, and is gone on this board. Ours also has SET › BAND-PULL (off by default): this rule the other way round, off keeps the frequency, on pulls it to the band start + 3 kHz; never a TX gate |
| SET › TX-EN | transmit switch; factory-off until enabled (image: off refuses keying and CAT TX, with NO TX shown; the first enable after the stamp is reset stores the RTC date, which System Info shows) | ON / OFF | OFF from factory | Ours: Configuration › TX Lock (UHSDR's saved Transmit Disable, off by default) |
| SET › KEY-VOLUME | key click volume; 0 turns the beep off (image) | 0-20 in steps of 1 | 10 (code) | Configuration › Key Beep Volume |
| SET › BACKLIGHT | LCD brightness: six duty levels on the backlight line (image) | 0-5, 5 brightest | 5 (code) | UHSDR's LCD dimming level |
| SET › LED_BRIGHTNESS | brightness of the light on PB9 (OVI40's green LED pin, dark in TX), six duty levels; not the key light's expander pin, and which light PB9 is has not been seen (image, `docs/reports/key-light.md`) | 0-5 | 5 (code) | none |
| SET › HOUR, MINUTE, SECOND | set the processor's real-time clock; when a GPS module was found at boot and has a fix, a screen routine copies GPS time into the RTC each time it runs, as UTC: no offset or time-zone setting found (image, gps-trace) | 0-23, 0-59, 0-59 | | none (RTC is set elsewhere in UHSDR) |
| SET › FAN-EN-TEMP | fan switch-on temperature; off again 1 degree below it (image) | 30-70 in steps of 1 | 45 (code) | none |
| SET › FAN-AUTO | fan speed follows temperature (four levels); off runs it at full speed when on (image) | on / off | on (code) | none |
| SET › VSWR-THRESHOLD | SWR protection trip point (image): after 25 SWR results in a row over it the PA bias and TX enables go off and VSWR-HIGH shows; the radio stays keyed with no output, and the power setting is not stepped (high). The trip is held while keyed; it clears on the first meter pass after the radio unkeys, so releasing PTT ends it and the next press transmits (high). A new SWR result comes at most about every 70-80 ms, from the main loop, so 25 in a row takes at least about 2 s (medium; the stock's averaging not settled, so it may be up to about 10 s, low). Skipped during the VSWR scan | OFF (1), 2-10 | OFF (code) | PA Configuration › VSWR-THRESHOLD; ours defaults to 3 and also unkeys, held until PTT is released (`docs/reports/tx-protect.md`) |
| SET › VSWR-TUNER | SWR the tuner accepts as matched | 1.5-8.0 in steps of 0.1 | 3.0 (code) | none |
| SET › TOT-TIMER | transmit time-out (image): counted only while keyed, restarted at each key-up; unkeys at the limit with no warning found (high); on HF only at full power (medium) | 40-60 s in steps of 1, then OFF | 60 s (code) | Configuration › TOT-TIMER; ours unkeys at every power level, and a PTT held at the limit keys again only once released |
| TX protection (no menu, image) | the next key-up is refused (NO TX with HIGH_TEMP, LOW_VOLTAGE or HIGH_VOLTAGE) with the PA over 70 °C (until 64 °C), the battery under 5.50 V (until 5.51 V) or over 17.5-18.0 V by band; a transmission under way is not cut and the power is not stepped (medium) | fixed | fixed | none; ours refuses key-up at the same bounds (from 71 °C, at or under 5.50 V until 5.52 V, from 18.01 V on HF or 17.51 V on VHF/UHF) and at an unknown reading, and a PA crossing 70 °C while keyed steps the power to the lowest level for that transmission |
| SET › AUTO-SLEEP | time before the backlight turns off | OFF, 10-150 s in steps of 10 | OFF saved, 80 s menu default (code) | Display › LCD Auto Blank |
| SET › VOX_EN | voice trigger on USB audio (image: works only while TX audio comes from USB; keys TX while the USB audio stream runs or when its level, averaged over 50 packets, passes the threshold; drops 50 clock ticks after both stop, likely 0.5 s; reads no level in mode 2) | on / off | off (code) | none in UHSDR. Ours: SET › VOX_EN (off by default) and VOX_THRESHOLD (1-100 % of full-scale peak, 10 by default, about -20 dBFS peak); it keys on the level only, through the same entry and TX check as CAT TX, so the hardware bound, TX lock and region lock apply; after a TX timer end, a trip or a refused key-up it stays off, VOX_EN shown as LOCKED, until turned off and on |
| SET › VOX_THRESHOLD | VOX level (image: keys above (setting + 4) × 10 on the averaged level; 0 turns VOX off) | 0-100 in steps of 1 | 1 (code) | none |
| SET › EX_SQL | squelch in all modes: outside FM, a level squelch on RF › SQL's threshold (image, medium-low) | on / off | off (code) | none |
| SET › DBM_EN | show signal in dBm | on / off | off (code) | Display › dBm display |
| SET › GPS_TRANS | pass GPS data out to sync other clocks: with the GPS/Beidou module, each burst it sends is passed on whole to the port that last sent CAT bytes (USB, Bluetooth or RS-232). The row switches the flag the forwarder tests; starting frequency hopping also switches it on (image, gps-trace, settings-trace-5) | on / off | off (code) | none |
| SET › Factory Reset (image, not in the manual) | a YES/NO switch kept as set, not a one-shot reset (image). Turning it to YES snapshots the VFO into a spare channel record, or, with a snapshot there, puts the VFO back from it; while YES, recalling a channel also brings back the settings stored with that channel. Writes RAM only: the snapshot reaches the user store in sector 14 at the next save; it never touches sector 15 or the serial EEPROM (`docs/reports/settings-trace-3.md`, medium) | YES / NO | NO | none |
| SET › HAM_AERA (image, not in the manual) | region: picks one of five band lists (up to 17 bands each) that the band keys, the VSWR scan and the band lookup use. TX is refused outside every band of the picked list, and in the 30 m band when a 10M-DISABLE flag is set; the band it finds also decides which bands count as V/UHF for the power path (bands 12-13 in the ITU lists, 11-15 in ALL and AIR) and, on one path, a lower drive on two upper bands. The ITU lists hold the HF ham bands by region (160 m from 1810 kHz in R1; 80 m to 3800, 4000 or 3900 kHz and 40 m to 7200 or 7300), plus 26-28 MHz, 118-225 MHz and 300-520 MHz as single bands, 70-74 MHz in R2 only, 2200 m and 630 m; ALL covers 1-330 and 400-520 MHz in slices; AIR is ALL without 134-225 MHz (`docs/reports/settings-trace-4.md`, high) | ALL, ITU_R1, ITU_R2, ITU_R3, AIR | ITU_R3 (code) | Ours: Configuration › Region |
| SET › FW-VERSION | firmware version, read-only | | | System Info › Firmware |
| ABOUT › CALLSIGN | call sign shown at boot | text | | none |
| ABOUT › MODEL, SN, HW, SW | read-only identity | | | System Info (partly) |
| AF › SVOL | speaker volume, 0 to the volume limit (16 by default) in steps of 1 | number | 16 (code) | Standard (volume is a front control) |
| AF › HVOL | front handset volume, 50-80 in steps of 2 | number | 73 (code) | none |
| AF › MIC | mic gain (advice: 70) | number | | Standard › Mic Input Gain |
| AF › CMP | mic compression (advice: 0; off for AM) | number | 0 advised | Standard › TX Audio Compress |
| AF › BAS, TRB | bass, treble, -20 to 20 in steps of 2 (the TX pair while transmitting) | number | 2, 0 (code) | UHSDR's bass and treble gain |
| RF › RFG | RF gain (advice: at most 50); 0-100 in steps of 2 with A, 0-48 in steps of 1 with B; sets a gain register over SPI | number | 40 (code) | none (stock's own) |
| RF › IFG | IF gain: the AGC threshold, -20 to 60 dB in steps of 5, shown 20 higher (0-80) | number | 40 shown (code) | Standard › AGC WDSP Threshold |
| RF › AGC | AGC speed: I, II, III, IV, V (slowest to fastest) and OFF, wrapping | steps | III (code) | Standard › AGC WDSP Mode |
| RF › SQL | FM squelch, 0-20 in steps of 1 | number | 12 (code) | FM squelch setting |
| RF › AMP | two settings, A and B, switching three expander lines; B also limits RFG to 48 | A / B | A (code) | none |
| RF long › USB / SDR | USB sound-card format | USB (WSJT-X etc.), SDR (HDSDR etc.) | | Debug › TX Audio via USB (not the same) |
| R/X long › RIT, XIT | receive and transmit offset | value x 20 Hz | | none |
| BW long › SPAN, REF, SPEED | spectrum width, level, speed | span as above | | Display › Spectrum Size, Scope Light, Scope 1/Speed |
| BW short › filter | digital filter width | up to 4.8 kHz | | Filter Selection › filter items |
| DSP › NR, NB, PEAK thresholds | NR strength 1-200 in steps of 5, NB 0-15, peak 200-5000 Hz in steps of 250; the lit slider is the active tool, all grey in FM | number | NR 160, NB 0, peak 750 Hz (code) | Standard › DSP NR Strength, RX NB Setting, manual peak |
| PA | transmit power | 5 W and 20 W ranges, fine steps | | PA Configuration › power adjust items |
| BAND long › KEY MODE | keyer type | manual / automatic | | CW › CW Keyer Mode |
| BAND long › KEY SPEED | keyer words per minute | number | | CW › CW Keyer Speed |
| BAND long › TX-RX | CW transmit-to-receive delay | number | | CW › CW TX->RX Delay |
| BAND long › STF | sidetone pitch | Hz | | CW › CW Side/Offset Freq |
| BAND long › STG | sidetone volume | number | | CW › CW Sidetone Gain |
| BAND long › TRAINING | practice mode, no transmit | on / off | | none |
| BAND long › DECODE | CW / RTTY decoder display | on / off | | CW › CW decoder enable |
| BAND long › THRESHOLD | decoder threshold | number | | CW › Signal threshold |
| SPLIT long › T-CTSS, R-CTSS | transmit, receive sub-tone | OFF or 67.0-254.1 Hz, index 0-56, one tone per detent (code) | OFF | Standard › FM Sub Tone Gen / Det: same fields, ids 302 and 307, same table |
| SPLIT long › L-Voice, L-Time | lead-in (tone burst) tone and length | L-Voice OFF, 1750, 2135 Hz; L-Time 50-300 shown as ms, counted in 10 ms ticks, saved clamp 200 (code, medium) | OFF; 100 (1 s) | L-Voice: Standard › FM Tone Burst (id 303); L-Time: none, UHSDR's fixed 1 s |
| A-CALL › KEY1-KEY4 | auto-call texts, sent in CW or RTTY | text, 100-byte slots, set by an outside command and shown in the dialog (code, medium) | "INPUT" shown when empty | none |
| A-CALL › COUNT | repeats | 1-1000 in the box, 1-999 by the encoder, saved 0-99 (code, medium) | 1 | none |
| A-CALL › DELAY | seconds between calls | 1-100 in the box, 1-60 by the encoder and saved (code, medium) | 5 shown, 3 saved | none |
| HFSS › Frequency Hopping | enable hopping (needs GPS sync); each hop tunes the next stored channel in order; a hardware timer steps the hops, and each rising edge on PB5 (the GPS pulse, a guess) restarts the pattern at the first channel, so the radios align once a second (image, `docs/reports/dmr-trace.md`) | on / off | | none |
| HFSS › Hop Count | hops per second, also how many channels the hop cycles through; the timer is set for that rate at every count from 1 to 1000, with a finer tick above 15 (image, high) | fixed 10 (manual); 0-1000 on screen, used as 1-1000 (image) | 10 | none |
| HFSS › Encryption, Secret Key | not supported (manual); stored and shown only: nothing in the hop step, the DMR stack, CAT or the audio path reads them (image, medium-low) | on / off; number | | none |
| HFSS › OWN ID, Target ID | in the image's screen, not the manual; stored and shown only, no reader outside the edit code (image, medium-low) | 1-255 | | none |
| VSWR scan › BAND, Marker, START | sweep SWR over the chosen band, keyed: 25 points in equal steps (the band's width over 25) from its lower edge, the next step when a new SWR reading comes in, stopping at the band's top edge; drawn as a VSWR / FREQ graph with the marker's frequency and SWR; the readings stay in RAM (medium; power low). Drive (image, medium): keys in mode 2 at the second of the two power levels, stepping from FULL before keying and back after, and restores the mode | the region's band list | | none |
| DMR › Call type | single, group, all | | | none |
| DMR › SLOT | time slot | 0 dual, 1, 2 | | none |
| DMR › TX_CC, RX_CC | colour codes | number | | none |
| DMR › CALL ID, OWN_ID | IDs | number | | none |
| DMR › CH_TYPE | DMR digital or DFM analog FM | | | none |
| DMR › RX_CTCSS, TX_CTCSS | sub-tones | tone list | | none |
| DMR › RXGAIN | receive IF gain | number | 3 advised | none |
| DMR › SQL | squelch, fixed | | | none |
| DMR › ENCRY, SEED | not supported | | | none |
| DMR (image) | the app starts only if the module is found at boot (input PI9 high), else "DMR NOT Detected!"; the DMR and dPMR stack is a third-party DMR module SDK in the form of an AT-style command server: it answers on USART1, its input buffer is never filled, it drives only a few GPIO lines (PB9, PB12, PG6, PG7, PC7, PG10) and the radio's own settings, and no DMR baseband chip is driven on any bus (image, medium) | | | none |
| RADIO (image) | broadcast FM receive: a frequency in MHz and its own volume bar, on a separate RDA5807-family chip on the PH7/PH8 two-wire bus (the pins of the expanders and the serial EEPROM). It opens only on receive. Opening powers the chip up (soft reset, reads the chip id, writes a start table chosen by that id, tunes 93.8 MHz), sets the chip volume from the saved setting and moves the audio from the receiver to the chip with three switch lines; closing powers the chip down and moves the audio back, through the same call the PTT release uses (radio-trace). Tuning 88.0-108.0 MHz in 100 kHz steps; the chip volume 0-15. The frequency (default 93.8 MHz) and the volume (default 6) are saved with the other settings; no presets, stereo indicator or RDS text. A second driver for the same chip (its random-access address, with seek and status reads) exists; what calls it is not traced | | | none |
| MESSAGE (image) | an icon and a name in the app list only (icon 6 of 12, index 5): choosing it does nothing, as the selection switch sends index 5 straight to its common exit (radio-trace) | | | none |
| Network (V3.7.7) | IP, gateway, auto-detect, connect status | see section 5 | DHCP | none |

SWR trip timing, trims and the TX timer (protect-trace-3):
- One SWR result per 6 main-loop ticks: the routine runs once per 10 ms tick, adds one forward and one reflected reading per call for 5 calls, and on the 6th works out the SWR from the averages and starts over. So 25 results over VSWR-THRESHOLD in a row take about 1.5 s, longer only when the loop runs late (high for the 6, medium for the 10 ms tick). The smoothed value the SWR bar shows (a quarter new, three quarters old) does not feed the trip.
- Per-band SWR trims: ids 45-55 and 496-498 (14 bands), default 100, range 0-200; the reading is scaled by value/100. Per-band forward power trims: ids 499-509 and 527-531 (16 bands), default 40, range 0-200; forward watts are scaled by 1 + (value - 100)/100 (high for the ids, defaults and ranges; setup-trace-4: slot k is the stock's band index k, high). No menu or calibration screen that sets them was found (not searched in full). Ours (tx-cal-import): read once from the serial EEPROM by the calibration import, kept as settings 440-455 (forward) and 456-469 (SWR), x1 when never imported; the band comes from the stock's band lists for our region setting. The forward reading takes the trim as the stock does; the meter shows the SWR trimmed by the stock's rule, while the SWR trip keeps the untrimmed reading, since the flag that gates the stock's trim is not traced.
- Band index (setup-trace-4, high): the stock keeps 17 bands per region (ALL, ITU 1-3, AIR, picked by the region setting) as start and size, a frequency f in band k when start <= f <= start + size, first match from 0; none gives index 17. ALL runs 160 m to 70 cm with no gaps (index 0 from 1 MHz, 11 74-118 MHz, 12 118-230, 13 400-520, 14 230-330, 15 330-400, 16 472-479 kHz); the ITU tables hold the amateur bands, with 11 at 26-28 MHz and 15 at 135.7-137.8 kHz. The SWR trim lowers the SWR only (applied when the trimmed value is smaller), only in TX, only when a flag byte is set, and above SWR 8 only on index 0-1; the SWR trip and the meter then see the trimmed SWR (high for the trip, medium for the meter).
- TX timer: when it unkeys, it also clears the flag the keying path sets on key-up; whether a PTT still held keys the radio again was not settled. No warning before the unkey was found (medium).

With the PTT held, the TX timer still ends the transmission: it clears the TX request and sets an unkey request, and the keying routine's next pass returns the radio to receive. That routine keys only on the request, which the held PTT does not set again, so the radio stays in receive (high for the routine; which press sets the request again, medium). The timer does not count while the first byte of the trim block is non-zero. Whether the stock shows a warning after the unkey is not known (low). The per-band SWR trims (ids 45-55, 496-498) and forward trims (ids 499-509, 527-531) likely follow the stock's band index: index 0, 160 m to 10 m, 6 m, then 74-118, 118-230 and (forward only) 400-520 MHz (low-medium); the screen that sets them was not found.

Not in the manual but in the strings: see Gaps and the report.

Receive DSP, read from the V3.7.6 image (`docs/reports/rx-dsp.md`): the stock's receive chain is UHSDR's, with its own panels on top.

- Filters: UHSDR's 30 widths (300 Hz to 10 kHz) and 87 filter paths, unchanged, relabelled by passband edges (for example 0 to 4.8k, or 500 to 2.3k for an SSB band-pass). SSB paths go to 10 kHz; 4.8 kHz is the manual's advice, not a limit. The three FM filters show their two-sided widths, 7.2k, 10k and 12k.
- WFM and NFM: both are UHSDR's FM demodulator at the 48 kHz IQ rate. WFM is its 5 kHz deviation setting and NFM its 2.5 kHz one; the mode name and the audio scale follow the same flag. It is not broadcast FM: no wider rate and no stereo decoder were found.
- BW: the stock keeps UHSDR's filter path code. The BW knob steps up or down through every path the mode allows, in table order, wrapping: CW 32 paths (300 Hz to 2.3 kHz), LSB, USB and digital 62, AM 21 (1.4 to 10 kHz), FM 3. The last path is kept per filter mode, not per band, and comes back on a mode change; only FM has preset memories (its three widths). Neither the path nor the per-mode memory is saved: every power-up starts from empty memories, so the first path a mode gets is the first one in the table it allows (CW and SSB 300 Hz path 4, AM 66, FM 1), and the bandwidth chosen is forgotten at power-off (UHSDR saves it). Mode and band come back from the settings store; after a settings reset the mode is LSB (start-trace).
- AGC, NR, NB, notch: UHSDR's WDSP AGC, noise reduction, noise blanker and LMS notch are all present. The DSP panel has NR, NB and PEAK sliders and a PEAK switch. The panel ranges, steps and defaults are in the tables above (`docs/reports/rx-panels.md`): most items are UHSDR settings with a panel range or step of their own; RFG, HVOL and A/B are the stock's own.

## 4. Interfaces

- USB-C to PC (p. 23): one cable gives a virtual serial port (CAT) and a sound card; Windows 10 driver only. Two output formats (RF long): USB for FT8 and logging software, SDR for CNSDR and HDSDR (I/Q).
- CAT (p. 23, 29-40): the maker's own open protocol (Appendix 2). Frame and checksum details are in `docs/hardware-reference.md`. A customised WSJT-X and a Hamlib library replacement exist (Jun 2025 notes).
- CAT handler in the V3.7.6 image (`docs/reports/cat-trace.md`): frames arrive on USB-C, the main serial port and a network stream, and each reply goes back on the port the last good frame came from. Over USB a frame must fit in one USB packet. A frame with a bad checksum is dropped without a reply. One command waits at a time and the main loop runs it.
- USB-C device in the V3.7.6 image (`docs/reports/usb-trace.md`): UHSDR's own composite device, left almost as UHSDR ships it. It runs on the chip's full-speed OTG core (PA11/PA12, internal PHY); the USB-A host is the other core, also full speed. Vendor id 0x5680, product id 0x5740, manufacturer "GHDZ Community", product "USB  PMR-171", interface "PMR-171 Audio Com", the same fixed serial number on every unit. One configuration, five interfaces: a CDC-ACM serial port (bulk 64-byte endpoints) and a USB Audio 1.0 sound card with one 48 kHz, 16-bit stereo stream each way. The baud rate, data bits and parity the PC sets are stored and ignored. DTR and RTS are kept (the PTT via virtual RTS setting reads them). Each serial packet is sorted by its first two bytes: two A5 bytes go to the stock CAT handler, two `-` bytes to a second text handler (not traced), anything else to a third byte buffer (likely UHSDR's own CAT input). The descriptors are fixed: the USB and SDR output settings change what the audio stream carries (the manual says I/Q for SDR), never its format.
  - Replies: most set commands answer by echoing the request; status (0x0B), parameters (0x2E), meter (0x2D), channel read (0x41), spectrum (0x39), device type (0x27, always 0), model id (0x53, 0x66) and a few others build their own reply; commands with no handler echo too.
  - CAT 0x28-0x37: 0x28 TX power (d0/10 or d0/5 by the power range), 0x29 and 0x2A RIT and XIT (d0 - 60), 0x2C the power range (medium), 0x2F-0x37 the CW_SET panel: key mode (0 AUTO-L, 1 AUTO-R, 2 KEY), sidetone gain 0-15, sidetone 400-2000 Hz (d0 x 10), TX-to-RX delay 0-50, an unknown 1-5 item, practice on/off, speed 5-48 wpm, decoder on/off, decoder threshold 1-50 (x 1000); each echoes. 0x2E reads back 30 of these settings in a fixed order, and 0x55-0x64 get or set per-band calibration values (0x56 the TX power table). Layouts: `docs/reports/bw-cat-trace.md`.
  - CAT 0x39 (spectrum, spectrum-trace): one frame per request, no on/off or rate byte; the PC polls. The frame is the 512-point display spectrum of a 1024-point FFT, each value rounded to a byte. On USB: A5 A5 A5 A5, a zero length byte, 0x39, the 512 bytes and 2 unset bytes, no CRC (520 bytes). On USART1: 7E 7E 7E 7E and 80 bytes picked evenly from the 512 (84 bytes).
  - CAT 0x44 (channel summary): d0 d1 a channel number, clamped to 0-999; the reply is 26 bytes: the number, then fields of that channel's stored record (two 4-byte values, likely RX and TX frequency, a 16-bit value and single bytes). CAT 0x04: with the FM broadcast radio on, it redraws and sends a cmd 02 reply holding the broadcast frequency (16 bits, 10 kHz units); otherwise no reply.
  - CAT 0x44's 26 bytes, against the channel record: the number (2), 4 bytes before the frequencies (record +0x14-0x17), the RX and TX frequencies (4 each), the mode byte, 7 unknown bytes, a 16-bit field (record +0x28, the DSP mode setting), 2 unknown bytes. No name and no tones (medium; start-trace).
  - CAT 0x55-0x64 (calibration get and set for the current band): a set only changes the working value. It is written to the serial EEPROM with every other setting when the settings are saved (the power-off and menu save path), so a CAT calibration change becomes permanent at the next normal power-off (medium; start-trace).
  - CAT 0x2C (TX power range): when d0 equals the current range, the range steps to the next one (wrapping) and is applied; any other d0 changes nothing.
  - MODE long press in FM flips the 5 kHz deviation flag (NFM/WFM) with no band or frequency test, in the same switch that flips the CW and SSB sidebands.
  - PTT and session: 0x07 keys (0) and unkeys (1), and 0x00 keys like 0x07 with 0; 0x01, 0x02, 0x05 and 0x08 choose their action by their first data byte.
  - Bands (0x1D): numbers 1-11 are 160 m to 6 m in order, 12 is 2 m, 13 is 70 cm; the 4 m slot can't be chosen over CAT. Ignored while transmitting.
  - 0x67 sets the model id that 0x53 and 0x66 report.
- RS232 and ACC: serial port and PTT output (p. 9). GPS data can leave by serial (V3.1.8) and as pass-through for PC time sync (Nov 2024).
- Bluetooth (p. 3, 21, 23): the radio shows as PMR-171-BT. Used as a headset-style audio link for wireless FT8 (FT8CN app), a music player (menu 7), the QRadioBLE app (control), the HAM-BOX app (custom digital mode: text, pictures, coordinates), and a Bluetooth microphone interface (Nov 2024).
- Network (p. 9 says reserved; guide for V3.7.7): see section 5.
- GPS (optional, GPS/Beidou): menu 3 shows UTC, position, speed, heading, altitude; also drives HFSS timing; the electronic compass / motion sensor (MPU6050 driver, Mar 2023) gives heading and attitude. The image looks for an MPU-9250 class part first (gyro, accelerometer and built-in magnetometer, fused by InvenSense's motion library into heading, pitch and roll) and accepts MPU-6050 class parts too. With the GPS/Beidou module only position fixes are read, so menu 3 shows latitude and longitude in decimal degrees, satellites and altitude in metres, and speed in km/h only with the cellular module (image, gps-trace). LoRa has a screen icon (p. 7) but no text.
- Serial ports in the V3.7.6 image (`docs/reports/uart-trace.md`), each 8 data bits, no parity, one stop bit, fixed baud:
  - USART1 (PB6/PB7, 115200): the Bluetooth module. At start-up the radio probes it with AT commands, names it after the model (`PMR-171-BT` here; the same table holds TBR-119, Q900 and others), sets up a BLE service (FFF0 with FFF1 and FFF2) and its volume. Afterwards it carries CAT, plus two short frames from the Bluetooth microphone that press and release PTT. Bluetooth audio does not pass through the processor's serial or I2S links: the module seems to handle it as analog audio.
  - UART7 (PF6/PF7, 9600): a CAT port, most likely the RS-232 jack. It takes the same frames as USB-C and answers the same way.
  - USART3 (PD8/PD9, 115200): a second CAT port that takes the maker's frames; which connector it reaches is not known.
  - USART2 (PA3, receive only) and UART4 (PH13, send only): the GPS module. The radio first tries a GPS/Beidou receiver at 9600, which it sets to send only position fixes (GGA); failing that, a cellular module with GNSS at 115200, which it polls for RMC, GGA and VTG and which can also send APRS position reports over the cellular link. With neither it shows that the GPS module was not detected.
  - CAT also works in a second form, the 5-byte commands of the Yaesu FT-817, on USB-C, Bluetooth and UART7. The radio tells the two apart by the length of each burst of bytes, which can misread a frame of the maker's protocol whose length is a multiple of 5.
  - The reply port is whichever link sent CAT bytes last, so one link's traffic can steal another's replies. GPS pass-through (SET › GPS_TRANS) seems to send the raw GPS sentences out on that same port.
  - Network: a LAN8720 Ethernet chip; CAT over TCP, port 8081 by default.
- DMR (optional module): menu 1; tested with Hytera RD980 repeater; works with Hytera and Motorola radios (Mar 2023). No encryption.
- USB host (HUSB): keyboard, mouse as encoder (V3.1.8), encoder wheel, stick.
- FM and repeater: UV segments, CTCSS, split offset.
- Audio out: AFO interface sends different audio per mode to external speakers (V3.1.4).
- ALE: added Jun 2025 (automatic link establishment); the notes say voltage display was removed because of it, to return later (the V2.1 manual still shows voltage).

## 5. Network remote (V3.7.7 guide)

1. Radio on V3.7.6 or newer (About page: long MENU). Before V3.6.0, back up data first: an upgrade may lose it.
2. Switch the radio to "Code" mode, then long press RF to choose.
3. Plug Ethernet into the rear port (a label may cover it). Power from the supply, never a charger.
4. Long MENU › Network: the local IP and gateway must match the LAN; most units detect them. "Success!" at bottom right means connected. If not, edit only Local-IP and gateway. As a last resort the guide says one resistor on the DSP board needs changing (picture only).
5. Go to the maker's WaveLink site, register, add a device (Radio or Power Amplifier), enter the SN from the About page, open it for the remote screen.
- Behind it: radio control by Ethernet TCP and audio by UDP (Nov 2024); DHCP (Mar 2026); network audio source selection fixed (Mar 2026). The service sits on the maker's cloud, so remote use needs their server.

## 6. Firmware update and calibration

- Update (p. 25-26): put `FW-NEW.bin` (exact name, no renaming) on a USB stick of 8 GB or less (the bootloader rejects bigger ones), plug into HUSB, hold Power. The bootloader finds the file, flashes it, shows progress and an error code on failure. At 100%, pull the stick and reboot; leaving the stick in reflashes. The history notes the "FLASH ECC error" bricking after an upgrade (Nov 2025 fix) and a black screen after refresh (Jun 2025).
- Bootloader (V3.7.6, traced statically, `docs/reports/usb-update.md`): it is UHSDR's own bootloader with small changes. Update mode is entered only when the key on PB2 is held at power-on (which key that is, is not confirmed); the stick is not looked for otherwise, and the app leaves no flag asking for an update. It opens `0:FW-NEW.bin` on a FAT stick, refuses a file over 1,966,080 bytes (error 3), erases from sector 1 up to the sector holding the file's last byte, then writes the file in 32-byte flash words, the last one padded with stale buffer bytes. No header, CRC or read-back; write failures are not reported. Sector 0 is never touched. At the end it waits for the key to be released and the stick removed, then restarts. With no valid app and no key held it switches the radio off. Error codes 0-8: none, USB, file not found, file too big, backup write, file read, flash write, erase, write protected. Strings also name a SPI flash and `Flash RESET`.
- Calibration: user calibration (frequency, voltage, S-meter) opened in May 2022 (V3.1.1); strings show "dBm calibrate", "Factory Reset", "factory setup". The V2.1 manual has no calibration chapter. From the V3.7.6 image: the calibration values are UHSDR's own menu entries (Freq. Calibrate, Voltmeter Cal., dBm calibrate, PA bias, RX and TX IQ balance and phase, 5 W and full power per band, SWR coupling per band group, RTC calibration), kept with UHSDR's ids in the serial EEPROM, not in flash. The stock marks 184 of its 352 setting descriptors as calibration: beyond those, it flags ids UHSDR uses for band memories (45-59), touch-screen calibration (392-403), a power setting (387) and 89 of its own ids above UHSDR's range (in 478-588: rows of power-like values, small steps 0-7 and a second frequency calibration). Most of these sit in arrays of one value per band slot (16 or 18 slots), shown together on a per-band row of the setup screen: a 0-200 row, two 0-7 rows, a 0-100 row (the current band's value doubled, up to 250, is used outside the screen) and a 1-250 row. What each calibrates is not traced yet; a second frequency calibration (id 546, ±1499) is shown and edited only by the setup screen (`docs/reports/setup-trace.md`).
- Per-band TX level (traced statically, `docs/reports/setup-trace-2.md` and `setup-trace-3.md`): the 0-100 row (ids 547-562,
  one value per band slot) is doubled and written to the MCU's DAC1. On the VHF/UHF band group it goes to channel 2 (PA5)
  and the power-scaled level to channel 1 (PA4); on HF the two swap, channel 1 taking this row and channel 2 the power
  level times the per-band power table (id 1) and a calibration factor. Channel 1 is always stepped up in three writes. The
  row never scales with the power setting, so it is a fixed per-band level, likely bias (low-medium). It is set at key-up
  and from the setup screen; no mode test in either writer (high for the formulas).
  Ours (tx-cal-import): read once by the calibration import and kept as settings 470-485 (unset when never
  imported), with a getter for the channel and value by band; nothing writes the DAC yet.
- Setup screen (traced statically, `docs/reports/setup-trace.md`): on the icon screen, focus SET and press MENU briefly. The radio asks for a six-digit code typed on the on-screen pad; the code chosen decides the level: user, agent or factory setup, each with its own title. A wrong or too-long code shows "Password ERROR" and clears the entry. A second code dialog accepts only the agent and factory codes. A long MENU press leaves, and the level is forgotten when the screen closes. The factory level shows every column of the per-band calibration row and opens an editor; user and agent see a shorter line. Which other items each level shows, and where the three codes come from, are not traced.
- Settings storage: two stores. UHSDR's menu settings and the calibration go to an I2C serial EEPROM (one 16-bit value per setting id, cached in RAM at boot); a bug where some units could not read it was fixed in Jan 2024. The stock's own data (1002 channel records, APRS callsign, SSID and passcode, DMR defaults, IP addresses and ports, FHSS bytes) is one 116,368-byte block at the start of flash sector 14, magic word 1, no checksum, saved by erasing the sector and writing the whole block. A blank or bad block is reset to defaults (callsign "NOCALL") with the message "Flash RESET". Sector 15 holds an older block in the same format that the app never reads or writes. Layout: `docs/reports/calib-format.md`, parser `firmware/calib/`.

## 7. Version history (newest first)

- V3.7.7 (July 2026, per the guide; image built 29 Jun 2026): no change list found. Image grew from 1.13 to 1.37 MB with an Opus audio codec (network audio, inferred); one new string "Mic/Line Select".
- V3.7.6 (30 Mar 2026; build stamp matches): network stack memory and driver fixes, DHCP, audio source logic, UV-band and NFM 21 MHz VSWR protection fixes, handset PTT power match, knob lag, old GPS modules.
- 21 Nov 2025: frequency hopping stability (disables spectrum), signal-setting CAT commands, IP entry error, FLASH ECC boot failure, channel-init fix with OUT_BAND_EN on by default, NFM PA freeze, BAND list overflow.
- 24 Jun 2025: adjustable power, better VSWR, network port off for faster boot, ALE, voltage display removed, custom WSJT-X and Hamlib library, black screen fix.
- 16 Nov 2024: Bluetooth mic interface, Ethernet TCP/UDP, 300-400 MHz transmit (MARS), better encoder, new GPS driver and pass-through, channels 100 to 1000, hops up to 1000/s, Ethernet channel read/write.
- 13 Jul 2024: power-amplifier link fix above 5 W; network driver (disabled in that build).
- 9 Jan 2024: EEPROM read fix. 27 Dec 2023: tuner restart fix.
- 19 Dec 2023: black screen, DMR repeater (Hytera RD980), adjustable power, approval-code display fix.
- 5 Dec 2023: network driver, key-press interference, encoder, input method window, DMR repeater link, UV high-power mode, no transmit in DMR radio mode, TX frequency change while sending, continuous-tuning algorithm removed.
- V3.4.0 (16 Apr 2023): NFM offset. V3.3.2 (20 Mar 2023): DMR power-on, MPU6050, channel save and write, DMR shortcut keys, Hytera and Motorola compatibility.
- V3.1.8 and V3.1.4 (22 Aug 2022): NFM modulation, mouse as encoder, GPS serial out, channel data fix, AFO audio out.
- 7 Jun 2022: Bluetooth input to headphone audio for FT8. V3.1.1 (4 May 2022): TX offset fix, user calibration, NFM sub-tone fix, new local oscillator driver.

### Upgrade reports from owners (5 Dec 2026)

An owner of a HW V4.0 radio posted on Facebook, in their words summarised here:
- Guohetec publishes a separate procedure for radios on stock below V3.6.0, because those versions kept the factory data differently, and its remote-control guide warns of data loss on a blind upgrade. Its steps set a known state first (USB mode, RX and TX bass and treble 0, AGC 3, the spectrum's REF and SPEED, the high-power range, a power cycle so it saves) and record the settings and factory data. Video: https://www.youtube.com/watch?v=WW6oMzqa1yI
- After moving up and down between versions, their radio showed much lower VHF/UHF transmit power under V3.7.6 and V3.7.7 (HF normal), named itself a Q900, and lost and regained saved settings between versions. VHF/UHF power came back on V3.4.6. Guohetec also warns about going below V3.6.0 and back up. A similar model-name report: https://forum.hamcq.cn/d/6258?tl=en
- What it means for us (our reading, not confirmed): the factory data's place or format changed at V3.6.0, and some stock versions may convert it on their first start. This unit has run V3.7.2 since it was dumped. Our calibration and channel readers come from the V3.7.6 image; radios that have stayed below V3.6.0 are untried. The model id our tables are keyed on can be wrong on a radio that names itself a Q900: check where we read it before trusting it on testers' radios.

## 8. Gaps (questions)

1. Defaults and ranges: almost every menu value has no range or default in the manual. Read them from the image or EEPROM? The SET menu's are answered from the image (`docs/reports/settings-trace.md`); A-CALL in part; SPLIT long and the VSWR scan are still open.
2. TOT-TIMER, AUTO-SLEEP, AGC, SQL, AMP units and steps are not given. AGC, SQL and AMP answered (`docs/reports/rx-dsp.md`, `docs/reports/rx-panels.md`): AGC has six steps (I-V, OFF), SQL 0-20 in steps of 1, AMP two settings (A, B). TOT-TIMER and AUTO-SLEEP answered from the image (`docs/reports/settings-trace.md`): TOT 40-60 s, or OFF, default 60 s; AUTO-SLEEP OFF or 10-150 s in steps of 10.
3. Power levels: what are the real steps between 5 W and 20 W, and per-band limits? (PA long press names "5 W and 20 W segments".) Partly answered from the V3.7.6 image (`docs/reports/settings-trace-3.md`, medium): two power settings, one per range: 0-20 in 1 W steps with a 20 W top, and 0-10 with a 5 W top (likely 0.5 W steps, a guess). A range flag picks which one applies. The drive is the setting over its top, times per-band calibration percentages (the per-band power rows of § 6); no other per-band cap found. Still open: the rest of the drive path and what decides the range.
4. Scanning: does stock have memory or band scan at all? The manual says nothing. Answered from the V3.7.6 image (`docs/reports/apps-trace.md`, medium): no memory, band or range scan; only the VSWR sweep and the DMR stack's channel scan.
5. Doppler tracking, ALE, LoRa, Q-CHAT, APRS and MESSAGE: listed, never described. Which work? Partly answered from the V3.7.6 image (`docs/reports/apps-trace.md`): Doppler, ALE, LoRa and Q-CHAT are not in it (no icon, screen or text). APRS is APRS-IS over the cellular module, not on air. MESSAGE is an icon with no screen of its own, and choosing it does nothing (`docs/reports/radio-trace.md`). Open: the DMR module's bus and chip, what starts the hop sync, and whether the FHSS key changes anything.
6. Network: the manual calls the port "reserved" while V3.7.7 needs it; the "Code" mode is not defined; the WaveLink cloud dependency is the opposite of our aims. Is there a LAN-only path?
7. Bootloader image check: only the file name and 8 GB limit are known. Does it check a CRC, a header or a version before jumping to the app? Answered by static reading of the V3.7.6 bootloader (`docs/reports/pin-map.md`): no. Before jumping to `0x08020000` it checks only that the app's first word, the initial stack pointer, lies in `0x24000000`-`0x24100000` (check at `0x0800268c`, called from `0x08002b3c` and again inside the jump at `0x08002af4`). No CRC, length, header or magic word over the app, and the CRC unit is never touched. A RAM word at `0x38000000` holding `0x99` sends it to the chip's ROM bootloader (`0x1FF09800`, at `0x080031a4`); a USB update file is refused above `0x1E0000` bytes (`0x08002a80`). Traced in full (`docs/reports/usb-update.md`): no check on the file but its size; erase by size from sector 1; PB2 held at power-on is the only way in.
8. Calibration screens: where are they, and what keys open them? Partly answered from the V3.7.6 image (`docs/reports/calib-format.md`): the calibration items sit in UHSDR's menu, and the stock adds a setup screen with three levels, "user setup", "agent setup" and "factory setup", each behind a code of up to six digits typed on an on-screen pad. Keys answered (`docs/reports/setup-trace.md`): SET on the icon screen with a short MENU press, then a six-digit code that picks the level. Partly answered for items: the factory level shows the full per-band calibration row, user and agent a short one. Still open: the full item list per level, and what most of the stock-only calibration rows calibrate.
9. V3.7.7 change list does not exist in the sources.
10. "OUT-BAND-EN" wording differs between the manual (locks band data) and the Nov 2025 notes (on by default): confirm sense on hardware. The board also has an unfitted ALL_BAND_TX strap (`docs/hardware-reference.md` § Straps) that the stock may read.
