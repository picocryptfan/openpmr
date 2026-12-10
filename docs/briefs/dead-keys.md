# dead-keys: the radio's keys and panels that do nothing yet (R/X, SPLIT, RIT, XIT, CTCSS, USB audio, long 1-4, Audio)

Agent: pmr171-dev, Opus high (UI and settings code; XIT reaches the TX frequency). Call budget 80, hard: 12 for reading, 40 for the code and host tests, 16 for builds, panelsim and the device rows, 12 for checks and the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min, panelsim about 20 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every stock behaviour you copy with its source. Written 10 Dec 2026 by the coordinator.

## Why
The owner: "we will emulate the functionality, and make heavy improvements" of the stock, and full control from the radio as well as a phone or laptop. `docs/reports/keep-audit.md` (read it whole: 58 lines) found these keys and panels doing nothing: line 34 (PA long done by pa-panel; R/X short, SPLIT short, `.` short, long 1-4), lines 36-39 (R/X long, SPLIT long, RF long panels; Audio panel's Speaker and Line out; RF panel's Attenuator), items 5, 6 and 9.

## Start
Worktree `/home/user/Work/pmr171-wt/dead-keys`, branch `dead-keys` in both repositories. Read by search: `firmware/uikeys/uikeys.c` (the key table, the panels, `NONE` sources), `pmr171/pmr171_uikeys_glue.c` in the fork (`ukg`, its default case and how pa-panel bound a row to a real setter: `docs/reports/pa-panel.md`), `docs/stock-firmware.md` and `docs/keys-plan.md` or the like (what the stock's keys do), the FM panel's tone items, the codec's USB gains, `ts.rit_value` and where RIT is applied, `glue_set_split`, the A-CALL app's start path.

## What to do
1. **R/X**: short selects RIT, XIT, off as the stock does; the knob or the panel sets the offset; the main screen shows it. XIT is new: it shifts the TX frequency only, and every TX rule (TX range, TX lock, the band's limits) sees the shifted frequency. Host tests: the TX range check refuses a key-up whose XIT-shifted frequency is outside the range and allows one inside; each fails with its line taken out.
2. **R/X long**: the stock's panel (keep-audit line 36: the RIT/XIT offset, value x 20 Hz); our "Repeater offset" rows go where the stock has them, or stay in the FM panel, whichever the stock does.
3. **SPLIT**: short turns split on and off through `glue_set_split` (VFO B for TX), shown on the screen; long is the CTCSS panel bound to the FM panel's tone items (T-CTCSS, R-CTCSS as the stock; L-Voice and L-Time only if ours has them, else listed).
4. **RF long**: the USB audio panel bound to the codec's USB gains and format.
5. **Long 1-4**: start A-CALL's slot 1-4 through the A-CALL app's own path (every TX rule, and a refusal shows its reason); never a new route to a key-up.
6. **Audio panel**: Speaker and Line out bound to their settings; **RF panel**: Attenuator bound or removed; **`.` short**: what the stock does, or nothing, said so.
Every row removed goes in `development/hidden-settings.md` with its reason. Host tests for each binding; each fails with its line taken out.

## On the radio
Build, install with `tools/swd/run.py flash-boot-test <elf> --write` (the owner's standing OK; never sectors 0, 14, 15 or the serial EEPROM; the store stays) once the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty; else wait up to 15 minutes, then report not run). Check items 1-4 and 6 by the scripted key row (`docs/device-runs.md` § Key row) and the link's state reads. Never press PTT, long 1-4, TUNE or hold `.`; no key-up of any kind; RIT and XIT back to off and split off at the end. Leave "USB control" on Allow and the store valid.

## Leave alone
`firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dk-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok, bank 1 free stated: a shared UHSDR file is compiled into the generic image too), panelsim, `node --test web/test/`, `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: counts, failures by name. Commit and push after each item, in both repositories where both change. Report `docs/reports/dead-keys.md`, at most 35 lines. Hand back at most 4 lines.
