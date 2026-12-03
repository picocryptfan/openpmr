# Test record: Beta 1's rows

One row for each test Beta 1 needs, in the order of `docs/release-1-roadmap.md` § What Beta 1 holds. Written 3 Dec 2026 from the roadmap, `docs/device-runs.md`, `docs/install.md`, `docs/reports/usb-update.md`, `docs/reports/tx-protect.md`, `docs/reports/tx-policy.md`, `docs/reports/board-check.md` and `docs/coverage.md`. Nothing here has been run.

## How a row is run and recorded

- A device row runs only with the owner's OK in the thread and agreed device hours (`CLAUDE.md`). SWD steps go through `python3 -I tools/swd/run.py <row> ...` (guards first, `docs/device-runs.md`); nobody types `openocd` by hand. A row with "to build" has a script or image that doesn't exist yet: it stays blank until it does.
- Every key-up row says "the owner there, and their OK for this key-up": lowest power first, a dummy load (an antenna only where a row says so), the owner watching the TX light with a hand on the power switch.
- The result column holds: date (UTC), the image (commit and the `FW-NEW.bin` size), pass or fail, and the SWD record's file name. A fail is never edited out: the row keeps it and a new line follows the fix.
- A fix or a surprise found on the radio adds a row (next free id in its group) with the test that would have caught it.
- Compare against the stock backup `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` (local only). No value from this unit (calibration, IDs, keys) goes in this file; results say match or differs.

## Group A: install and the way back (must pass, roadmap item 1)

Before, for A1 to A7: battery charged, a FAT32 stick of 8 GB or less, the probe on `P6`, `tools/swd/run.py probe` passing. "Sectors" below means 0, 14, 15 and the serial EEPROM.

| Id | Proves | Before | Steps | Pass mark | Who | Result |
|---|---|---|---|---|---|---|
| A0 | The baseline to compare with | Stock firmware as found | `probe`; `verify-app`; `verify-store`; `verify-protected` (sectors 0, 14, 15); save the EEPROM read (to build, A8) | Guards pass; sectors 1-9 and 10-15 match the backup; `verify-protected` exit 0 (its record keeps the sector 0, 14, 15 hashes); EEPROM hash saved to the local runs folder | Owner OK for SWD | |
| A1 | Which key pulls PB2 low at power-on; the update screen shows; a stick left in does not reflash on a normal power-on | Stock, stick with no `FW-NEW.bin` | Owner: radio off, stick in, hold BAND (then Power if BAND does nothing), power on; read the screen. Then power on with the key not held | Update screen text seen and key named in the record; the key-not-held start runs the installed firmware | Owner | |
| A2 | Our image installs by stick (first time) | `tools/make-update.py` on our build's `.bin` accepted it; `FW-NEW.bin` on the stick; stock running | Install steps in `docs/install.md`; then `heartbeat` (our image) and `verify-store` | Screen: "USB Disk detected.", erase percentage, "Finished."; radio starts our image; `heartbeat` exit 0 (stage 6, counter moving, no fault); A8 | Owner | |
| A3 | Same, second time (our image over our image) | A2 passed | As A2 | As A2 | Owner | |
| A4 | The stock `FW-NEW.bin` puts the stock back (first time) | Our image running; the stock's own `FW-NEW.bin` (kept locally) on the stick | Install steps; then `verify-app`, `verify-store`, A8 | Stock starts; sector 1-9 hashes equal the backup or, for a different stock build, the file's own hashes (note which); A8 passes | Owner | |
| A5 | Same, second time | A4 passed | As A4 | As A4 | Owner | |
| A6 | A second round trip in order: ours, stock, ours, stock ends on stock | A2-A5 passed | Repeat A2 then A4 once more | Each leg as above | Owner | |
| A7 | An interrupted install recovers with the stick | A radio with spare time, not the owner's only one | Power off at about 50% of the erase; hold the update key with the stick in again | Install completes; A8 passes. Optional: only with the owner's OK for the risk | Owner | |
| A8 | Sectors 0, 14, 15 and the serial EEPROM unchanged after each of A2-A6 | After each install | `verify-store` (sectors 10-15, sector 14 may equal the newest `save-store` copy; 15 against the backup); `verify-protected` (sectors 0, 14, 15 against the backup, 14 may equal the newest `save-store` copy); to build: a way to read the serial EEPROM over SWD (`eeprom-cache` reads only the stock's RAM copy, and only after a save) | All hashes equal A0's; EEPROM bytes equal | Coordinator | |
| A9 | Our image on a board it doesn't know runs receive only | An image where the board check reads "unknown" (a test build that forces it, or the radio's expander A answer changed: to build; the host test `txp_check_tx_board` already covers the logic); no TBR-119 or Q900 in hand | Boot it; read the start-up strip; try each TX source (PTT, CAT, tune, CW) with the owner there, dummy load, lowest power, in each of the three TX ranges | Strip says "Unknown board: receive only"; every key-up refused with "Unknown board"; no TX light; the PMR-171 image still keys (A10) | Owner, OK for each key-up | |
| A10 | This unit is recognised as the PMR-171 | Our image, normal start | Read the start-up strip; `diag` on our image | No "Unknown board" strip; the board read as PMR-171 in `diag`'s lines | Coordinator | |

## Group B: TX protections (must pass, roadmap item 2)

Every B row with a key-up: the owner there, and their OK for this key-up; lowest power first; dummy load; a power meter on the load where a row reads power. Our image installed (A2 passed).

| Id | Proves | Before | Steps | Pass mark | Who | Result |
|---|---|---|---|---|---|---|
| B1 | TX range "filters" is the default and keys inside the filter bound | Fresh settings (after A2) | Read the TX range menu; key one HF, one VHF and one UHF frequency inside the filters at the lowest power | The menu reads "filters"; each keys; TX light on | Owner, OK for each key-up | |
| B2 | "filters" refuses outside the filter bound | As B1 | Pick a frequency inside a band but outside the filters (a gap in the filter table); try to key | Refused with the policy's text; no TX light; no key-up | Owner, OK for this key-up | |
| B3 | "regional" keeps to the region's bands inside the filter bound | Region set (ITU 1, 2 or 3 or Canada); range "regional" | Key inside a region band; try a frequency inside the filters but outside the region's bands | First keys; second refused "Outside region" or the range's text | Owner, OK for each key-up | |
| B4 | "wide open" skips the filter bound and nothing else | Range "wide open" | Try a frequency outside the filters at the lowest power, then trip the SWR (B9) | Keys outside the filter bound; the SWR trip still acts | Owner, OK for each key-up | |
| B5 | TX lock | TX lock on | Try PTT, CAT PTT, tune, CW keying | Every key-up refused "TX locked"; off again, keys | Owner, OK for the key-up after unlocking | |
| B6 | Region lock and region select | Region lock on with no region; then a region | Try setting the lock with none (refused "Pick region 1st"); pick a region; key inside and outside | The setter refuses with none; inside keys, outside "Outside region" | Owner, OK for each key-up | |
| B7 | Each setting survives power-off | B1, B3, B5, B6 settings changed | Power off and on; read the menu | Values as set | Owner | |
| B8 | The filter relays match the stock's, band by band, no key-up | Stock running in receive: `tune --label F` for each F (7-1, 70, 145, 145-fm, 435, 1296 and one frequency inside each band edge pair the filter table splits); then ours at the same frequencies: `diag` (our expander shadows, the band path's calls) | Compare expanders 3 and 4 (relay number, strobe, pins 15, 7, 8, 9-12) between the two records. To build: a compare script, since the stock's `tune` reads stock addresses and ours has its own | Same relays at every frequency tested, listed per band in the record | Coordinator; the owner sets the frequency | |
| B9 | The SWR trip acts | Threshold 3 (the default); a mismatched load (an open or a 50 ohm load with a stub), lowest power | Key; watch the status text and the SWD record (`diag`: expander 2 bits 3, 4 and the DAC read 0 after the trip, to build) | Unkeys after 25 bad results in a row; "VSWR-HIGH" shows; PTT must be released to key again | Owner, OK for this key-up | |
| B10 | The temperature trip acts | A test build forcing a reading of 71 degC (or a heated PA, owner's call), or a reading of 71 forced over SWD (to build) | Try to key at 71, then at 64 | Refused ("HIGH_TEMP" or "NO TX: PA TEMP") from 71 up; keys again at 64 or below; while keyed, power drops to minimal | Owner, OK for each key-up | |
| B11 | The battery trips act | A bench supply on the battery connector or a forced reading (5.50 V; 18.01 V HF; 17.51 V VHF/UHF) | Key at each value, then back inside the window | "LOW_VOLTAGE" at 5.50 V or below, cleared from 5.52 V; "HIGH_VOLTAGE" as the limits say; keys again inside | Owner, OK for each key-up | |
| B12 | The TOT timer acts | TOT-TIMER 40 (also 60, the default, and OFF) | Hold PTT on a dummy load at the lowest power | Unkeys at 40.00 s (60.00 s at 60) with "TOT-TIMER"; a held PTT does not key again until released; OFF never unkeys (check to 90 s) | Owner, OK for this key-up | |
| B13 | The trip path drives the hardware to its receive state | During B9, B10, B11, B12 | `diag` or a `gpio --label tx-trip` read right after each trip | PA bias DAC channels, expander 2 bits 3 and 4 and (when driven) PB1 and PA9 at their receive levels. To build: PB1 and PA9 and DAC channel 1 are not on the trip path yet (`docs/reports/tx-protect.md`) | Coordinator | |
| B14 | Power per band at each step from the unit's calibration | Dummy load; a power meter with a known error; lowest step first | For each band (160 m to 70 cm) and each power step, key briefly (a tune carrier) and read the meter | Each reading within the limit set in the band's table; never above the PA's rating; values noted per band and step. To build: the list of steps and each band's limit from the calibration (no values here) | Owner, OK for each key-up | |
| B15 | The refusal texts: model unset, frequency 0, no table row | A test build or settings that set each | Try to key | Each shows its own text (NO TX: MODEL, FREQ, SETTING) and nothing keys | Owner, OK for each attempt | |

## Group C: ships as ready (roadmap items 3 to 7)

One row each. The state says what `docs/coverage.md` recorded on 3 Dec 2026: "tried on the radio" or "not yet". A row moves to "tried on the radio" only with its result filled in.

| Id | Proves | Before | Steps | Pass mark | Who | State | Result |
|---|---|---|---|---|---|---|---|
| C1 | Receive, per band and mode, 160 m to 70 cm in SSB, CW, AM, FM | Our image, antenna | Tune a known signal in each band and mode; `audio --label rx` once | Audio heard; S-meter and frequency read right against a signal generator or a known station | Owner | tried on the radio (the owner heard the receive on 1 Dec 2026; bands and modes not recorded); the rest not yet | |
| C2 | Broadcast FM (RDA5807) | Antenna | Tune a station | Audio heard | Owner | not yet | |
| C3 | The unit's calibration: S-meter and frequency | Signal generator | Feed S9 and a known frequency | Within the stock's reading | Owner | not yet | |
| C4 | The noise tools: both NRs, NB, the manual notch | A noisy HF signal | Each on and off | Each audibly acts (the owner found DSP did nothing on 1 Dec 2026: recheck) | Owner | not yet | |
| C5 | The new screen as the mockup | Our image | Compare the main screen with the mockup | Layout matches | Owner | not yet | |
| C6 | Settings and channels kept after power-off | Change a setting, store a channel | Power off, on | Both kept | Owner | not yet | |
| C7 | The tuner (ATU) | The ATU, a mismatched antenna, lowest power | Start a tune | Tunes; SWR falls | Owner, OK for this key-up | not yet | |
| C8 | The SWR sweep | A dummy load, then an antenna | Run the sweep | Plot drawn, the trips still act | Owner, OK for each key-up | not yet | |
| C9 | The CW keyer | Paddles, a dummy load | Send at the lowest power | Correct dits and dahs, speed set | Owner, OK for this key-up | not yet | |
| C10 | The web app over USB-C: control, settings, spectrum, waterfall, channel backup | A laptop with the browser | Connect; change a setting; back up and restore the channels | Each works with no other software | Owner | not yet | |
| C11 | CAT for Hamlib, flrig and the stock PC software | A laptop; the port opened with RTS and DTR low | Run each client's frequency, mode and PTT-less reads; hamlib-check's 0x0B reply | Each client reads and sets frequency and mode | Owner watching the TX light | not yet | |
| C12 | USB audio | A laptop | Record the receive; play into the radio | Both ways work | Owner | not yet | |
| C13 | Key slots and the Keys screen | Our image | Set a key in a slot; show the screen | Stored, shown, kept after power-off | Owner | not yet | |
| C14 | Hopping and the cipher between our radios and apps | Two of our radios or an SDR (Waiting on me 22) | Link with a pattern and key | Decoded on the second unit | Owner | not yet | |
| C15 | FT8 and FT4, receive then send | Antenna; for send the owner, a dummy load first | Decode on a busy band; send on the dummy load | Decodes; the transmit slot keys and unkeys on time | Owner, OK for each key-up | not yet | |

Each dated row in "State" is edited to "tried on the radio" in this file, and the release notes copy that column.
