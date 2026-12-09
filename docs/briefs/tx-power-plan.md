# tx-power-plan: the plan to find why TX power falls short, ours and the stock's, HF and VHF/UHF

Agent: pmr171-dev, Opus xhigh (design: the plan for the owner's most important feature). Call budget 60, hard: 40 for reading, 15 for writing, 5 for checks and the report. Read by search and ranges, never a whole long file. Never guess (a hard rule since 8 Dec 2026): every fact with its source, every inference marked as one, what isn't known said so. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "We really need to do a deep dive and figure out why both stock and us have this tx power problem. Users note vhf and UHF have been not transmitting on stock on the latest firmware either. Make a plan and tell me what you need to completely exhaust every avenue to solve this problem if we have to turn on ultracode or set you to max so be it. But this is the most important feature we need". The radio is meant for 20-25 W on HF (the owner, 9 Dec).

What's measured (sources below), in short:
- Ours, 40 m: about 1.2-1.3 W at full, by the radio's own meter only; never on an outside meter. Half drive 0.1 W, a quarter under 0.05 W: the chain expands (`docs/reports/tx-selftest-9dec.md` items 2-3).
- The stock on this radio, by the owner's meter (8 Dec): about 1 W at its "10 W" setting and 21 W at full (SSB with the mic). Today by the radio's own meter: its settings 1 and 5 ("5 W") under 0.05 W; at setting 10 the SWD link failed as it keyed, and one poll read 0.16 W at the key-up (item 11).
- The stock's I/Q factor at setting 10 is 1.05 times our power factor at step 12 (item 11): the digital drive factor matches at matching settings, so the loss, if real, is after it, or in our meter.
- With the ST-Link on, SWD fails from about 1 W out and the USB CAT unkey needs retries; the owner says it was plugged in on 8 Dec too (`docs/device-runs.md`, the ST-Link rule).
- Users report the latest stock firmware doesn't transmit on 2 m and 70 cm. Ours refuses V/UHF (reason 57). Whether this radio's stock backup transmits there: not tried.

## Read (by search and ranges)
`docs/reports/tx-selftest-9dec.md` (whole, it is short); `git show rf-pa:docs/reports/rf-pa.md` (§ 4, the hypotheses and tests); `docs/reports/pa-study.md`, `hf-power.md`, `tx-power.md`, `tx-drive.md`, `tx-carrier.md`, `tx-norf.md`, `tx-path.md`, `rf-switch.md`, `power-trace.md`, `tx-cal-import.md` (their findings and open items); `docs/hardware-unknowns.md` (the TX and PA rows); `docs/hardware-reference.md` (the TX chain, by search); `git show stock-sit:docs/stock-sitting.md` (§ 1-3); `docs/stock-firmware.md` (TX, by search); `STATUS.md` § Waiting on me (search "TX power").

## What to write
`docs/tx-power-plan.md`, at most 150 lines, for the owner:
1. **What's known**: the TX chain stage by stage, I/Q samples to the antenna, HF and V/UHF, for both firmwares: what's measured, what's inferred, what isn't known, each with its source.
2. **Every avenue**: each hypothesis that could explain ours at full against the stock's, the stock's own steep curve (its "5 W" giving under 0.05 W), and no V/UHF output; our meter being wrong counts as one. For each: the test that settles it, what it needs (static work; an SWD read at 0.3 W or less with the ST-Link on; the owner at the radio with the ST-Link unplugged; a tool), its cost in agent jobs and sittings, and what each outcome means. Order: cheapest decisive test first.
3. **Tools that let the work go on with nobody at the radio**, each with what it settles and a rough price, or "not known": for example a receiver near the radio read by this PC (relative output, sideband, harmonics, V/UHF presence), a USB-read DC current meter on the radio's supply (PA current, either firmware), ferrite chokes or a switched USB hub so SWD and CAT survive key-ups. Judge each; add others.
4. **How to run it**: the jobs and their order, models and efforts (the owner allows max effort and a multi-agent workflow for this), what runs in parallel, what waits on the owner.
5. **What the owner must do or decide**, shortest list first, each with a recommendation.

Nothing about TX outside the ham bands, and no TX tests outside them (the owner, 9 Dec). No dummy load exists, ever. No unit calibration, DAC, EEPROM or TX IF values: give ratios or fractions. Plain words, Canadian spelling, no legal commentary.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. No device, no builds, no `openocd`, no serial port. Scratch under `$CLAUDE_JOB_DIR/tmp/txpp-*`.

## Checks
Every source the plan cites exists (`ls`, or `git show` for a branch). Commit and push branch `tx-power-plan`. Report `docs/reports/tx-power-plan.md`, at most 10 lines. Hand back at most 4 lines: the three avenues you rank first.
