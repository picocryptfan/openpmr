# bw-cat-trace: the BW key, the WFM check and the CAT commands still unread

Brief: `docs/briefs/bw-cat-trace.md`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small local scripts outside the repository; fork `pmr171` read only (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build of the fork, no code changed. Written 29 Nov 2026 UTC. `ts` is the stock state struct `0x2405d3a0`; d0 is the first data byte (`ts+0x51a`), d1 the second.

## Commits
`33666f8` `docs/stock-firmware.md` (BW bullet, CAT 0x28-0x37 sub-bullet); then the commit holding this report.

## 1. BW (filter path), high unless marked
- The stock keeps UHSDR's filter code unchanged: `NextApplicableFilterPath` (`0x08034350`), `IsApplicableFilterPath` (`0x08034318`), the path memory `filter_path_mem[5][5]` at `ts+0xdc` (u16, 10 bytes per filter mode), the current path `ts.filter_path` at `ts+0x10e`, the 87-path table `FilterPathInfo` at `0x080d817c` (mode mask at +8).
- Memory defaults: only UHSDR's `AudioFilter_SetDefaultMemories` (`0x080346b0`): FM slots 1, 2, 3 = paths 1, 2, 3. No other mode gets slots.
- Stepping: the BW knob (`0x080520b4`, encoder delta sign) calls the next-path routine with `PATH_UP` or `PATH_DOWN` and `PATH_ALL_APPLICABLE`, not `PATH_USE_RULES`: it walks every path whose mask has the filter mode, in table order, wrapping, and stores the result as the mode's last used path (slot 0). So the cycle per mode is (path ids, width of the path's filter):
  - CW: 32 paths, 4-35, 300 Hz to 2.3 kHz. LSB, USB and digital (filter mode SSB): 62 paths, 4-65, from 300 Hz up (top end medium). AM and SAM: 21 paths, 66-86, 1.4 kHz to 10 kHz. FM (NFM and WFM alike): 3 paths, 1-3 (UHSDR 3.6k, 5k, 6k; shown 7.2k, 10k, 12k).
- Direct set (`0x0805143c`, called by CAT, the filter list and channel recall): clamp 0-87, store, then normalise to the next applicable path from p-1 upwards and store it as last used.
- After a mode change (`0x08033728`): `PATH_LAST_USED_IN_MODE`: the mode's slot 0, or with it empty the next applicable path above the current one. Kept per filter mode, not per band (LSB, USB and digital share one; AM and SAM share one, medium: the demod-to-filter-mode map `0x080342f4` not compared). A channel recall sets its own path.
- Start path after a reset: unknown. No settings-table row points at `ts+0x10e`; with every slot 0 the first path is the first applicable one above the saved path. If that path is 0: CW and SSB 4 (300 Hz), AM 66 (1.4 kHz), FM 1 (inference, low).

## 2. WFM
Not traced (budget). The rx-dsp finding stands: MODE long press toggles the 5 kHz deviation flag in FM. Whether it checks band or frequency: unknown.

## 3. CAT 0x28-0x37 (all echo the request unless said), high unless marked
- 28 TX power (TX side): with power range `ts+0x128` = 1, `0x24017014+0x2de` = clamp(d0/10, 0, 10); with range 0 and the TX check `0x0804ee70` clear, `+0x2df` = clamp(d0/5, 0, 20); then the power label ("%u W") redraws. Medium on the units.
- 29 RIT: `ts+4` (s16) = clamp(d0, 0, 120) - 60; on flag `ts+0xba` = (value != 0); `ts+0x282` = 1. 2A XIT: the same on `ts+6`. UHSDR's RIT/XIT values.
- 2C (TX side): when d0 equals the power range `ts+0x128`, the lock `ts+0x5d` is clear and the TX check passes, calls `0x08056c1c` (guess: toggles the range). Medium. V3.7.6: that call is the power range toggle, which also swaps the PRE PA Bias values (`stock-376-pa-bias`, static).
- 2D meter (cat-fix). 2E: the parameter block, below. 2F-37: the CW_SET panel:
- 2F KEY MODE: clamp(d0, 0, 2): 0 -> `ts+0x11a` = 1, `+0x11c` = 0 (AUTO-L); 1 -> 1, 1 (AUTO-R); 2 -> 2, 0 (KEY). BUG is on the panel only. UHSDR keyer mode (1 iambic A, 2 straight) and paddle reverse (medium).
- 30 STG (sidetone gain): `ts+0x21` = clamp(d0, 0, 15). 31 STF: `ts+0x120` (u32) = clamp(10 d0, 400, 2000) Hz, UHSDR's sidetone frequency.
- 32 TX->RX delay: `ts+0x11f` = clamp(d0, 0, 50) (UHSDR's CW RX delay, medium). 33: `ts+0x131` = clamp(d0+1, 1, 5), then a two-way item clamps it to 1-2 (field unknown).
- 34 TRAINING (practice): `ts+0x5c0` = clamp(d0, 0, 1). 35 KEY SPEED: `ts+0x11b` = clamp(d0, 5, 48) wpm (as 0x08), re-applied when the mode `ts+0xb3` is CW (2).
- 36 DECODE: `ts+0x295` = clamp(d0, 0, 1). 37 THRESHOLD: `0x2400025c+0xc` = clamp(d0, 1, 50) x 1000 (decoder threshold, medium).

## 4. Other replies
- 0x2E reply, 30 data bytes in order: volume, HVOL-50, mic, CMP+1, bass+20, treble+20, RFG, AGC threshold+20, SQL, AGC mode+1 (OFF reports 0), A/B, NR strength, NB, peak/50 (/100 with the 10 kHz flag), a byte at `0x24010fe0+0xbfd`, 21-`ts+0x148`, 31-`ts+0x150`, four bytes `ts+0x22c`, `+0x23c`, `+0x230`, `+0x238` (setters not traced), key mode (AUTO-L 1, AUTO-R 2, KEY 0; any other value leaves the byte stale), TX->RX delay, training, STF/10, STG, speed, decode, threshold/1000, `ts+0x131`-1. So 2E reads back 0D-17, 1E-20, 23, 24 and 2F-37. The key-mode code differs between set (2F) and report: kept as found. High for order, medium for the unknown bytes.
- 0x55-0x59, 0x62-0x64 (`0x08058970`) and 0x60, 0x61 (`0x08058a36`): get/set of a calibration parameter for the current band `ts+0xa9`. Ids: 55->8, 56->1, 57->9, 58->2, 59->4, 62->5, 63->6, 64->10, 60->3, 61->7. d0 0 gets, else sets the value d1 (60, 61: d1-100); reply cmd, (d0 != 0), value byte (60, 61: value+100). Id 1 is the per-band TX power table (`ts+0x16d` or `+0x17f` by range); the others are per-band or per-mode words (unknown). The setter only clamps and stores in RAM (`0x08049010`, clamps by `0x08047a7c`); a later save not traced. Medium.
- 0x39, 0x44, 0x04's reply: not traced (budget). d17: the stock truncates (cat-fix); recommendation: truncate, so the PC software shows the stock's number.

## Ours beside the stock (`firmware/cat`)
Match: 29, 2A, 31, 32's clamp. Mismatch: 28 (ours 0-100, the stock divides by 10 or 5), 2C (ours a bool). Missing in ours: 2F, 30, 33-37 as levels (they echo only), 2E's layout (`fill_params` has no layout), 55-64 (no reply).

## 5a. rx-config list (fork), whole
1. BW knob: step with `PATH_ALL_APPLICABLE` up/down (UHSDR's encoder call) and keep the result as the mode's last used path; FM keeps slots 1-3. Test: in SSB, 62 steps up return to the start path.
2. CW panel KEY MODE on keyer mode and paddle reverse: AUTO-L iambic A, AUTO-R iambic A reversed, KEY straight. Test: CAT 2F 0/1/2 then 2E byte 21 reads 1/2/0.
3. CW panel STF 400-2000 Hz step 10 on the sidetone frequency; STG 0-15 on the sidetone gain; KEY SPEED 5-48 on the keyer speed. Test: 2F-37 sets read back in 2E.
4. CW panel TX->RX delay 0-50 on the CW RX delay; DECODE on/off and THRESHOLD 1-50 (x1000) on the CW decoder's settings; TRAINING a new field. Test: as 3.
5. RIT/XIT: d0-60 on UHSDR's RIT and XIT values, on while nonzero. Test: CAT 29 d0 70 gives +10 and the RIT flag.

## 5b. firmware/cat list (later job), whole
1. 0x2E: document the 30-byte order in `cat_dispatch.h` beside `fill_params`. Test: a fake fill checks each byte position.
2. 0x2F-0x37 as levels with the stock's clamps (2F 0-2, 30 0-15, 33 d0+1 in 1-5, 34 and 36 0-1, 35 5-48, 37 1-50); 31 and 32 already. Test: clamp edges per command, echo kept.
3. 0x28: the stock's scale (d0/10 to 0-10, or d0/5 to 0-20 by range) in the glue, inside the TX policy. Test: d0 100 gives 10 and 20.
4. 0x2C: act only when d0 equals the power-range byte (verify `0x08056c1c` first). Test: unequal d0 changes nothing.
5. 0x55-0x64: a get/set hook with the id map above and the 100 offset for 60, 61; never a flash or EEPROM write. Test: get and set reply layout per id.
6. d17: truncate (mV/100). Test: 0x0B d17 for 1299 mV is 12.

## Device run would confirm
1. Turn BW in USB and count the steps until the width repeats (62). 2. Change mode and back: the width returns. 3. Send 2E and compare bytes with the panels. 4. Long press MODE on HF and on 2 m.

## Checks
`make -C firmware check test` on 33666f8 (the stock doc commit; this report commit changes docs only): exit 0, every suite passed or ok with 0 failures; si5351 skipped (no fork in this worktree), as before.

## Next
Trace the WFM long press (find the MODE key handler; look for a band or frequency test before the deviation flag toggles), then 0x39 (`0x0804d338`), 0x44 (`0x0804e0d4`) and 0x04's reply (`0x080528b8`); then the coordinator moves list 5a into `docs/briefs/rx-config.md`.
