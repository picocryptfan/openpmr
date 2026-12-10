# cat-fill: the CAT replies and controls that are empty or do nothing (from cat-parity)

Agent: pmr171-dev, Opus high (control code; the tuner command can key the radio). Call budget 80, hard: 10 for reading, 45 for the code and host tests, 15 for builds and the device rows, 10 for the report. Run times on this busy machine: a build 3-6 min. The full `make check test` and panelsim are the coordinator's (the merge check): run only the suites you change and add. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every stock behaviour you copy with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/cat-parity.md` (this branch; read it whole). Programs that speak the stock's CAT (the stock's PC programs, logging and digital-mode programs through hamlib) see S0, no power, no SWR and no clock from ours, and several of their controls do nothing.

## Start
Worktree `/home/user/Work/pmr171-wt/cat-fill`, branch `cat-fill` in both repositories (main based on `cat-parity`). Read by search what the report names: `firmware/cat/`, the fork's `pmr171_cat_glue.c` (around :559-560 and each command's case), where ours keeps each value (the S-meter, forward power and SWR in `firmware/meters/`, the supply voltage, the filter, NR, NB, the tones, the compressor, the scope span, the clock from GPS or the RTC), XIT from `dead-keys` (`docs/reports/dead-keys.md`), and the stock tuner's behaviour (`docs/stock-firmware.md`, the tuner: "We do what stock did. For all tuner preferences and settings").

## What to do, in this order
1. **0x0B and 0x2D**: fill every field the stock fills, in the stock's units and scaling, from ours' live values; a field ours has no value for says so in the report. Host tests on the frame bytes for known values.
2. **Controls**: filter 0x18, NR 0x19, NB 0x1A, tones 0x26, compression 0x10, spectrum 0x23-0x24, clock 0x52, XIT 0x2A, VFO select 0x1B with A=B, power off 0x0C (as the stock does it, or say why not), each through the same setter the radio's own keys or Settings use. Host tests for each; each fails with its line taken out.
3. **Tuner 0x21**: as the stock does it; a tune or scan that keys the radio goes through every TX rule (TX lock, the TX range, the watt limit, the SWR trip) like any other key-up, with host tests; no key-up on the radio in this job.
4. The eight commands whose meaning isn't known stay as they are; list them.

## On the radio
After radio-check-2 is done (the radio is free: no `openocd`, `fuser /dev/ttyACM0` empty; else wait up to 15 minutes, then report not run): install with `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays) and read 0x0B and 0x2D back by CAT on a received signal; set and read back items 2's controls except power off. Receive only: no CAT 0x00, 0x07 or 0x21, no key-up of any kind. Leave "USB control" on Allow and the store valid.

## Leave alone
`firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/cf-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok, bank 1 free stated), the suites you changed or added, `firmware hamlib` if a reply it reads changed. Any new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push after each item, in both repositories where both change. Report `docs/reports/cat-fill.md`, at most 30 lines. Hand back at most 4 lines.
