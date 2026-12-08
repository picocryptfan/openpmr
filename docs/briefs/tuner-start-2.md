# tuner-start-2: the relay state after start-up, the stock's callers, tuner.h's comment

Agent: pmr171-dev, Opus high (relay code on the TX side). Call budget 30, hard: 8 for reading, 15 for the code and tests, 7 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it.

Worktree `/home/user/Work/pmr171-wt/tuner-start`, branch `tuner-start` in both repositories (main 0fb64e82, fork 3c83b9db). Read `docs/reports/tuner-start.md` (its Next), row 45 of `/home/user/Work/pmr171-wt/hw-unknowns/docs/hardware-unknowns.md` (`grep -n "^| 45 |"`), then the tuner glue's relay state and `firmware/` tuner.h by ranges. The stock image is `~/Work/pmr171-re/vendor/PMR-171/V3.7.6/FW-NEW.bin` with the tools in `tools/boardchips/`; read only, never copy its code or data into the repository.

1. The stock's start-up routine `0x0806d250`'s three callers: does any path skip the relay sequence (tuner off, a model, a board variant)? Make ours follow what they show; if they don't settle it, say not known and keep running it at every start.
2. The tuner glue's relay state: set it to where the relays end after the start-up sequence (row 45: wanted versus latched), so the first band match switches only what differs, with a test that fails before.
3. tuner.h's "code 2i sets relay i": correct it to row 45's table.

The tune itself stays held off. TX Lock's default and the TX range's default stay as they are; every protection holds. Other jobs run beside you: `store-v2`. Stay out of its files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/hardware-unknowns.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/tst2-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/tuner-start-<fork hash>.elf`, checked to exist), test_expander, test_tuner, test_mainview, test_rfpath. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step. Report: a section "Part 2" in `docs/reports/tuner-start.md`, at most 10 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
