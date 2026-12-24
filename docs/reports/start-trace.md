# start-trace: start state, the 0x55-0x64 save, MESSAGE, RADIO's bus, 0x44's fields

Corrected 29 Nov 2026 by jt-recheck: the app list's selection switch is the tbb at `0x080592c4`, cases 0-11 in icon order; case 5 (MESSAGE) goes straight to the common exit, as radio-trace found.

Brief: `docs/briefs/start-trace.md`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small scripts in the job's analysis folder; UHSDR read in the fork, unchanged (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build, no code changed. Written 29 Nov 2026 UTC. `ts` = `0x2405d3a0`.

## Commits
`4f1234b` this report (start state); `2893fe0` `docs/stock-firmware.md` (BW start path, RADIO's bus, MESSAGE's index, CAT 0x44 and 0x55-0x64 sub-bullets); then this report's updates.

## 1. Start state (high unless marked)
- The stock keeps UHSDR's settings loader (`0x0804a250`, UHSDR's `UiConfiguration_LoadEepromValues`): band/mode read as one split value (mode `ts+0xb3`, default 1 = LSB, range 0-8; band index `ts+0xa9`, default 1, range 0-16), then the frequency (default 0, so the band's default through the limit check). With defaults requested (the settings reset) the mode is forced to LSB, as in UHSDR. UHSDR's band default is 0 (80 m); the stock's is index 1 (which band that is in the stock's band table: not read).
- The filter path is never saved or loaded. The only stores to `ts.filter_path` (`ts+0x10e`) are the RX setup (`0x08033728`, UHSDR's `AudioDriver_SetRxAudioProcessing`, query `PATH_LAST_USED_IN_MODE`) and the set-path routine `0x0805143c` (CAT and menu, path clamped 0-87). The only stores to `filter_path_mem` (`ts+0xdc`) are `NextApplicableFilterPath` (slot 0) and UHSDR's `AudioFilter_SetDefaultMemories` (`0x080346b0`, FM slots 1-3 = paths 1-3). No code or data word holds either address.
- So every power-up, not only a reset, starts with path 0 and empty memories: the first RX setup takes the first path above 0 whose mode mask has the filter mode (computed from the path table): CW and SSB path 4, AM (and SAM) 66, FM 1. The path then sticks per mode until power-off. This settles bw-cat-trace's inference (now high; "ts starts zeroed" is medium: the startup copy was not read).
- UHSDR is the same apart from the band: it saves `filter_path_mem` in its config store (`UiReadSettingEEPROM_Filter`), the stock dropped that, so the stock forgets the chosen bandwidth at power-off.

## 2. The 0x55-0x64 save (high on the handler, medium on when)
- The handler (`0x08058970`, `0x08058a36`) only calls the clamp-and-store routine `0x08049010` (set) or its getter (`0x08048e10`); it never saves.
- The store targets have rows in UHSDR's descriptor table (`0x080e6468`, 372 rows of 24 bytes): ids 131 and 113 (per-band power tables `ts+0x16d`, `+0x17f`), 75 (`ts+0x48`, FREQ_CAL), 178 (`+0x218`, voltmeter), 379 (`+0x264`, dBm), 486, 487 (`+0x5d0`, `+0x5d1`), 546 (`+0x5dc`). These are calibration ids of the serial EEPROM store (calib-format).
- Saving: the EEPROM write-back (`0x0806e234`, the 0x498-byte write) is called from UHSDR's settings save (`0x0804a440`/`0x0804a53c`), reached from `0x0805624c`, which also saves the sector 14 block (`0x08051048`: channel save and flash save) and is called from the menu handler and the power-off path (medium: the caller names are inferred from what they call). So a CAT set is RAM only until the next settings save, then permanent in the EEPROM.

## 3. MESSAGE (low)
- The app list is a 12-icon view filled by `0x08091604` from a {bitmap, name} list: DMR, A-CALL, DIR, NETWORK, FHSS, MESSAGE, MUSIC, VSWR, APRS, RADIO, SET, ABOUT. MESSAGE is index 5. The selection switch was not found (the init routine has no callers in the cache: it is reached through a dialog callback pointer). What it opens: not traced.

## 4. RADIO's bus (high unless marked)
- `0x0806b450` starts with `0x0805da34` and ends with `0x0805da88` on GPIOH: pin 8 is switched to output and toggled as data, pin 7 as clock (start: data high, clock high, data low, clock low; stop the reverse). So it is PH7 SCL, PH8 SDA, the bus our expanders and the EEPROM use.
- Address: 8-bit 0x20 write, 0x21 read (7-bit 0x10, the RDA5807's sequential mode that starts at register 02h). synth's 0x22 accesses (7-bit 0x11) are the same chip's random-access mode (medium: `0x0805ef60`'s bus routines not compared).
- Step: the SPACE bits come from the shadow and the app steps 100 kHz; no step setting found (low: not searched). Audio path to the speaker: not traced.

## 5. CAT 0x44 (medium; corrected 10 Dec 2026, `docs/reports/cat-hop.md`)
- Correction: the base `0x2401773c` is the block, and records start at its +0x24 (CAT 0x41 `0x0804e050` reads the frequencies at base +0x3C and +0x40, record +0x18 and +0x1C). So 0x44's base +0x70-0x89 is record +0x4C-0x65, the DMR fields; the next two bullets and the 0x44 job line below are wrong.
- The record read is `0x2401773c` + 0x74 n, offsets 0x70-0x89; calib-format's frequencies (+0x18, +0x1C) and mode (+0x20) land on 0x74, 0x78 and 0x7C, so the channel record starts at +0x5C of that base.
- Reply data: 0-1 n (BE); 2-5 record +0x14-0x17 (in calib-format's guessed name stretch: unknown); 6-9 RX frequency (+0x18, BE); 10-13 TX frequency (+0x1C, BE); 14 mode (+0x20); 15-21 +0x21-0x27 (unknown, includes the u32 at +0x24); 22-23 +0x28 (DSP mode, as a 16-bit value, low); 24-25 +0x2C, +0x2D (the u16 stored + 60: unknown). No tones (+0x34, +0x38) and no name.

## Lines for later jobs
- rx-config: start with the mode's first allowed path (CW and SSB path 4, AM and SAM 66, FM 1) at every power-up; mode default LSB after a reset; whether to save the per-mode path (UHSDR does, the stock doesn't) is the owner's call, the default being the stock's (not saved).
- cw-cat: 0x55-0x64 sets change RAM only; never write them to the EEPROM (the stock saves them at the next settings save; ours never writes the EEPROM). Get and set replies as bw-cat-trace.
- 0x44 job: reply n (BE), 4 bytes from record +0x14, RX and TX frequency (BE), the mode, 7 bytes from +0x21, the 16-bit field at +0x28, 2 bytes from +0x2C; send zeros for the unknown fields until a device run names them.
- broadcast FM app: it may share PH7/PH8 with the expanders through the same driver and refusals (address 0x10/0x11, outside 0x50-0x57).

## Device run would confirm
1. Power-cycle, check BW on LSB, CW, AM and FM shows paths 4, 4, 66 and 1. 2. CAT 0x44 for a stored channel against the channel screen (bytes 2-5, 15-25). 3. CAT 0x55 set, power off and on, 0x55 get: value kept. 4. Open RADIO with a logic probe on PH7/PH8: writes to 0x20.

## Checks
`make -C firmware check test` on `353cdcb`: exit 0; cat, txpolicy, calib, expander, rfpath, keys, spipll, eepromcal, bk4819, exp4, tune passed with 0 failures; si5351 and flash store skipped (no fork in this worktree), as before. Docs only; build folder removed.

## Next
MESSAGE: find the app list's dialog callback (the pointer to `0x08091604`'s caller) and its switch case 5; RADIO's audio path (a switch bit or the codec input when RADIO opens: the callees of `0x0806b0f0`, `0x0806b094`); 0x44's unknown bytes against a device run.
