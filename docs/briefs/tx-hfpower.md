# tx-hfpower: where the stock sets TX power, traced from its power setting

Agent: pmr171-dev, Opus high (static reading of the stock image; no code). Call budget 40, hard: 34 for the trace, 6 for the report. Never guess (a hard rule since 8 Dec 2026): each claim with its address; what the image doesn't settle, say is not known and what would settle it. Written 8 Dec 2026 18:39 UTC by the coordinator.

## Why

The owner asked how the stock sets power. On 8 Dec the owner keyed the stock on 14.2 MHz SSB at full power (their meter: 21 W) and at the 10 W setting (meter: 1 W): both PA DAC channels read the same, so HF power isn't set by DAC1. `docs/reports/tx-power.md` decoded the DAC formulas (VHF/UHF channel 1 follows `ts+0x27`) and left "where the stock sets HF power" untraced.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-hfpower`, branch `tx-hfpower` (main 38174e79). Read by search and ranges: `docs/reports/tx-power.md`, `tx-static.md`, `docs/hardware-reference.md` § TX DAC values and § TX/RX sequence, `docs/stock-firmware.md` (the power setting's row and its CAT command). The stock image with `tools/stock-ana.sh` on `~/Work/pmr171-re/swd/dump-20261127-124626/flash_2M.bin`; any listing stays outside the repository.

## Trace

1. The power setting: its store field, its menu handler and its CAT write; the variable it sets (`ts+` offset), its range and steps, per band and per mode if it differs.
2. Every reader of that variable in TX: what it scales (the TX audio or I/Q level in the DSP, the codec's output gain, a BK4819 power register on VHF/UHF, an expander bit, the DACs), with the formula and the calibration it uses, HF and VHF/UHF separately.
3. Why the 10 W setting gives about 1 W on this radio, if the formula shows it (a table, a calibration value, a curve); else not known.
4. How our build sets power now (UHSDR's TX level and power factors, `firmware/txswitch`, `pmr171_txprotect_glue.c` fold-back), side by side with the stock's, and what a job would change to match it.

## Report

`docs/reports/tx-hfpower.md`, at most 30 lines; the formula also in `docs/hardware-reference.md` § TX DAC values (a TX power part). No value from this unit (the trace is of the code; calibration values stay out). Commit and push. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`, no builds. Scratch under `$CLAUDE_JOB_DIR/tmp/hp-*`. Hand back at most 4 lines.
