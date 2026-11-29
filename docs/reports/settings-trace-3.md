# settings-trace-3: Factory Reset, HAM_AERA's TX side, the VSWR scan, the PA steps and CAT 0x0B's byte 11

Brief: `docs/briefs/settings-trace-3.md`. Stock V3.7.6 image from the SWD backup, read with `tools/stock-ana.sh` and a linear-sweep listing. Nothing built, no device.

## 1. Factory Reset (row 20 of the SET list; medium)

- The row is a YES/NO byte (`0x24017014+0x2e5`, stepped 0-1 at `0x0804405c`), then `0x080499a0` runs. It is not a one-shot reset: the byte stays as set and the value column shows YES or NO from it (`0x0804d224`).
- With YES, `0x080499a0` looks at the 0x74-byte work record (`0x240176c8`). If its first u16 is 0x59, it copies the work record into channel record 1001 (`0x24033cf4`, in the RAM image of sector 14) and recalls record 1001 (`0x080551f8`). Otherwise (`0x08049944`) it marks record 1001 with 0x59, saves the current VFO state into it (`0x08050df0`, the channel save, RAM only) and copies it to the work record. With NO it does nothing.
- While the byte is YES, every channel recall also loads the channel's own stored settings (record bytes 0x64-0x6e into the live state, `0x080553c4`).
- Flash and EEPROM: its own code writes RAM only: no call to the flash erase or program code, no I2C. Record 1001 lives in the RAM image of sector 14, so the change reaches sector 14 at the stock's next user-block save (`0x0806c488`, which runs when its save flag is set; not traced from here). It never writes sector 15 (no app code does, `docs/reports/calib-format.md`) and has no direct path to the serial EEPROM. The static call graph reaches flash and I2C code only through long paths (9 or more calls) inside the recall's retune and mode code, which a static read can't rule out but which are the radio's normal tuning paths. Plainly: it does not erase anything; at most it changes channel record 1001 in sector 14.

## 2. HAM_AERA (TX side, described only; medium)

- The five lists: `0x080e619c` holds five pairs (list pointer, name): ALL `0x240004c0`, ITU_R1 `0x24000478`, ITU_R2 `0x24000430`, ITU_R3 `0x240003e8`, AIR `0x24000508`, each 18 words in RAM (pointers to start and width pairs). Changing the setting (`0x08043afa`) stores the pick in `0x240003e4` and redoes the band (`0x0805139c`). The lists' contents come from RAM data set up at boot: not read (Next).
- Band lookup `0x0804591c(freq)`: returns the band index 0-16 in the picked list, or 17 when out of every band; 20 readers of the pick.
- `0x0804ee70` (called the TX check in earlier reports) is a V/UHF test: true for bands 12-13 with ITU_R1-R3, 11-15 with ALL or AIR. The power code (`0x08045978`, reader `0x08045ae4`) uses it to pick its path; on one path (board variant A = 2, bands 14-15) it scales the drive by 0.3 when the model id (`+0x5a2`) is above 3 or the region is ALL or AIR (low on the meaning).
- No TX refusal on `ts+0x5bd` found in these readers. OUT-BAND-EN (298) and TX-EN (169): not traced (Next). Receive: the pick only names bands; no receive limit found. UHSDR match: ours, Configuration › Region.

## 3. VSWR scan (TX side, described only; medium, power low)

- Main loop `0x080572c8`: runs while its run flag (`0x24017014+0x258`) is 1 and the radio is keyed. Band from the BAND pick (`ts+0xa9`) in the region list; step = band width / 25; 25 points (index 0-24, `0x24033e10`), frequency in `0x24033e14`, written to the VFO each step.
- Start (scan flag `ts+0x5b0` clear): sets the VFO to the band's lower edge, clears the 25-float reading array (`0x240171cc`), sets the flag. Each pass: when the SWR float (`0x24016fc0+0x20`) changes, stores it at the point and steps. So the dwell is one SWR reading, no timer found.
- Stop: frequency past the band's top edge, then run and scan flags cleared and `0x08057234` called (likely back to receive). No SWR trip inside the scan found (VSWR-THRESHOLD's own check may still act). Shows F: and VSWR: text and the graph. Saved: nothing (RAM only).
- Power: the scan flag skips part of the power code's tail (`0x08045d16`); the level used is not traced. UHSDR match: none.

## 4. PA power steps (gap 3; TX side, described only; medium)

- Two settings: `0x24017014+0x2df` 0-20 (20 W top) and `+0x2de` 0-10 (5 W top, likely 0.5 W steps: guess); CAT 0x28 sets them (`docs/reports/bw-cat-trace.md`). `0x08045978` picks one by the range flag `ts+0x128` (and `+0x142`, `+0x255`) and the top, 5.0 or 20.0.
- Drive: the setting over the top, times per-band calibration percentages (`ts+0x5d0`, `+0x5d6` over 100, and a per-band u16 over 100 for bands 14-15), then a ceiling check at 0.55 (low). No other per-band cap found. UHSDR match: its power level and the per-band 5 W and full power adjust (§ 6 of `docs/stock-firmware.md`).

## 5. CAT 0x0B byte 11 (high)

- `0x0804ec90` returns bit 6 of `ts+0x214`: 0 for VFO A, 1 for VFO B. The status line shows "V-A" or "V-B" from the same bit (`0x0804eca8`), blank when `ts+0x298` is set. The bit is cleared at `0x08046c0c` and set at `0x08046d04`. So Hamlib and PanCAT are right; ours' on-channel guess is wrong: d11 should carry the VFO (0 A, 1 B).

## 6. Doc

`docs/stock-firmware.md` § 3: Factory Reset, HAM_AERA and VSWR scan rows; gap 3 partly answered.

## Commits and checks

- `7031843` report (Factory Reset); `71e34bc` `docs/stock-firmware.md` § 3 cells and gap 3; `369c678` report (items 2-5).
- Checks on `369c678` (docs only): `make -C firmware check test` exit 0, every suite passing, 0 failures; si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. Budget: the tooling (a full annotated listing, call-graph scripts, kept in STOCK_ANA_DIR) took Factory Reset to about 20 calls, so items 2-4 are shallower than planned.

## What a device run would confirm

1. Factory Reset YES then NO: the VFO snapshot and back, nothing in sectors 14-15 changes until a save (SWD read, with the owner's OK). 2. The scan's 25 points and its power on a dummy load. 3. The power steps per range. 4. 0x0B d11 after `V VFOB` reads 1.

## Next

Left: HAM_AERA's list contents (find the RAM init of `0x240003e8`-`0x24000550`), OUT-BAND-EN and TX-EN's readers, the scan's power, the drive path's tail (`0x08045d0c` on), what sets the range flag `ts+0x128`; from settings-trace-2: TX-EN's date stamp, VOX source and hang, the dimming tick rate, GPS_TRANS's port (`0x0803a768`). Fork: d11 from the VFO (cat job). Next step: a settings-trace-4 job of about 40 calls on that list, starting at the RAM init of the band lists.
