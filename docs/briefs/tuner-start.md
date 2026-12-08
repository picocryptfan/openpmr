# tuner-start: the tuner relays at start-up exactly as the stock does it

Agent: pmr171-dev, Opus high (relay code on the TX side). Call budget 40, hard: 6 for reading, 22 for the code and its tests, 12 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/tuner-start`, branch `tuner-start` in both repositories (main 13e8f2f5, fork 9cad5af3: `tuner-switch`'s heads). The owner: "We do what stock did. For all tuner preferences and settings."

Read row 45 of `/home/user/Work/pmr171-wt/hw-unknowns/docs/hardware-unknowns.md` (`grep -n "^| 45 |"`; branch hw-unknowns dd6279d5, static from the stock image): the stock's start-up pulses all 20 tuner relays through the group-0 and group-1/2 strobes, then source codes 6 and 4, and it ends with a seven-step sequence for ours. Then, by search and ranges, `docs/reports/tuner-switch.md` (the start-up pulse it found) and our start-up relay code in the tuner glue and `firmware/` tuner module.

1. Replace our start-up pulse with row 45's sequence: the codes, the order, the group strobes with their exact levels (group 1 leaves exp 5 bit 10 low with no wait, as the row says), and the waits. Say whether the stock's start-up does this whatever the tuner on/off setting, from row 45's call path; if the row doesn't settle it, say not known and keep the stock's path as the row gives it.
2. A host test (`test_tuner` or the glue's) that records the expander writes at start-up and checks them against the sequence, shown failing on today's code (say the result before your change).
3. Correct the hardware reference's tuner paragraph as row 45 lists (search "tuner" in `docs/hardware-reference.md`).

The tune itself stays held off; no relay moves while the tune is held (tuner-switch's count) except this start-up sequence. TX Lock's default and the TX range's default stay as they are; every protection holds.

Other jobs run beside you: `integ-9` (merging tuner-switch now), `store-v2`, `nor-flash`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/hardware-unknowns.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tst-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/tuner-start-<fork hash>.elf`, checked to exist), `test_tuner` and `test_mainview`, and panelsim's tuner scenes alone if it has a scene filter (say if not). The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step, in both repositories where both change. Report `docs/reports/tuner-start.md`, at most 15 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
