# radio-check-10: band moves keep the mode, the band list recalls, merge 23 on the radio, receive only

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 40, hard: 6 for reading, 6 for the script, 20 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 11 Dec 2026 by the coordinator.

## Why
`dial-fix-3` (`docs/reports/dial-fix-3.md`, read it whole): a frequency jump (STATE_SET without a mode, CAT 0x09, keypad entry) into general coverage files under the nearest band, and any jump keeps the mode in use (digital mode and CW side too); a STATE_SET's own mode wins; only the band list's pick brings a band's frequency and mode (in FT8, the FT8 dial). radio-check-9 (`docs/reports/radio-check-9.md`) failed a STATE_SET to 14.360 MHz staying on 40 m, and saw CAT 0x09 from 80 m LSB come up in USB. The radio runs merge 22. Merge 23's ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc10/merge23-e5d223f8.elf` (master 9662b595, fork e5d223f8).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-10`, branch `radio-check-10` (main only). Read by search: `docs/device-runs.md` § Guards and the `symbol` row; radio-check-9's report, scripts and evidence in `/home/user/.claude/jobs/8d7d82b5/tmp/rc9/` (reuse them).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc10/`
At each read point, read only: the link STATE, `df` (tune_new), `ts` band, `dmod_mode` and digital mode, the 80 m, 40 m and 20 m entries of `vfo[]`, `pmr171_autosave`.
1. **Install** merge 23: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` 1; `diag` no problems; `store-check` valid; the dials as before the install.
2. **Jumps keep the mode**: from 40 m USB, STATE_SET 14.360 MHz (no mode): `ts.band` 20 m, USB kept; after the save 20 m's memory 14 360 000, 40 m's its last 40 m dial. From 80 m LSB, CAT 0x09 to a frequency inside 20 m: LSB kept. A STATE_SET with a mode: that mode.
3. **Knob past the edge**: on 20 m, tune by the link's encoder from inside 20 m to past 14.350 MHz: `ts.band` stays 20 m.
4. **Band list recalls**: go to 80 m, wait for the save, BAND (release at least 100 ms after the press), pick 20 m by the encoder and `OPKEY_KNOB`: the radio on 20 m's memory (frequency and mode), not 14.074 MHz. One band whose memory is outside it (read first): its list frequency.
5. **Reads**: `SET_GET` 0x1030 (the CAT sandbox: off) and 0x40AA (SSB TX filter).
6. **End state**: 40 m and 20 m's memories back on their usual frequencies; 3.503 MHz LSB, Hop off, VFO mode, split off, RIT/XIT absent or 0, "USB control" Allow, `store-check` valid, `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install; no SWD write at all. The report gives the frequencies chosen and read; no channel content.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc10/`.

## Report
`docs/reports/radio-check-10.md`, at most 25 lines: each row pass or fail with its values. Commit and push branch `radio-check-10`. Hand back at most 3 lines: the failures first.
