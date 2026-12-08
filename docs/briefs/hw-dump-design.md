# hw-dump-design: one read-only ST-Link dump for other people's radios, a public summary, and a guide for their Claude

Agent: pmr171-dev, Opus xhigh (other people's radios, their calibration and stock firmware). Call budget 40, hard: 15 for reading, 20 for the design, 5 for the report. Design only: no code, no device, no `openocd`. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

## Why

The owner (6 Dec 2026): "make a stlink script to run and collect data for debugging different hardware versions and radios. Or a Claude.MD for those with Claude to do the work and pass it back off to us"; then: "It should be a complete data dump script". The firmware must stay flashable on the TBR-119 and Q900 too (CLAUDE.md), so testers with those radios are the main users.

## Start

Worktree `/home/user/Work/pmr171-wt/hw-dump`, branch `hw-dump` (main f8fd3f01). Read by search and ranges: `tools/swd/run.py` (its docstring, the row lists and guards at 231-240, how it refuses writes, RDP checks), `tools/swd/standin_openocd.py` (how the rows are tested without a radio), `docs/hardware-reference.md` (the memory map, the serial EEPROM, the expanders, the board-model and variant tables), `docs/hardware-unknowns.md` (what a dump from other units would settle), `docs/install.md` (how testers get set up). RM0433 is at `~/Work/pmr171-docs/rm0433.pdf` (read sections with `pdftotext -f N -l M`, never the whole file).

## The design, in `docs/hw-dump-design.md` (at most 120 lines)

1. **What is read**, each with its address and size from RM0433 or our docs: both flash banks, option bytes, any OTP or system memory the H743 has, the device and unique ids, RAM areas, the stock store, the serial EEPROM, peripheral and GPIO registers, which I2C and SPI chips answer. For each: whether it can be read with the core running (AP reads), needs a halt, or needs code run on the MCU (the EEPROM and chip probes); what each of those costs in risk. Leave out what can't be read without risk, and say so.
2. **Safety on a radio we've never seen**: never a flash write or erase, never the option bytes, never RDP changes; the RDP level checked first, and on level 1 nothing that would trip a mass erase. A halt never while the radio may be transmitting (how the script makes sure: PTT and PA lines, or not halting at all), and the core always resumed; what happens if the probe is pulled midway. What the script refuses on an unknown IDCODE or flash size. The same openocd guards as `tools/swd/` or stricter.
3. **Two outputs**: the full dump kept only on the tester's computer as their own backup (stock firmware and their calibration: never in a public issue or our repositories, sent to us privately only if they choose), and a summary safe for a public GitHub issue: ids (the unique id hashed or left out: decide and say why), versions, hashes, sizes, pin and strap reads, which chips answer, no firmware or calibration bytes. Name every summary field.
4. **The tester's side**: one command, its prerequisites per OS (openocd, an ST-Link V2, which header and wires on each model, the radio on its own battery), what it prints, how long it takes; a `CONTRIBUTING-HARDWARE.md` that a tester's own Claude can follow with the same guards and hand back the summary. Plain words, Canadian spelling.
5. **Tests without a radio**: how the stand-in openocd checks every refusal and both outputs.
6. **The code job** that follows: files, size, model and effort, test list.

No legal commentary. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hwd-*`. Commit and push the design and a report `docs/reports/hw-dump-design.md` (at most 20 lines: the choices, what's not known, the open questions for the owner with your recommendation each). Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
