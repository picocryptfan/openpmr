# hw-static-3: rows 5 and 18 of the hardware-unknowns plan, from the stock image, no device

Agent: pmr171-dev, Opus high. Call budget 35, hard. Static only: no build of ours, no device. Never guess (a hard rule since 8 Dec 2026): what the image can't show is written as not known, with what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left and stop.

Worktree `/home/user/Work/pmr171-wt/hw-unknowns`, branch `hw-unknowns` (main c8c8f366). Read `docs/hardware-unknowns.md` by search and ranges: the "hw-static" section at the end, rows 4, 5 and 18, and the reports and tools they name. The stock code: row 45's addresses match the SWD flash dump under `~/Work/pmr171-re/swd/` (dump-*/flash_2M.bin), not `~/Work/pmr171-re/vendor/PMR-171/V3.7.6/FW-NEW.bin`; say which image each address you give is from. Tools in `tools/boardchips/`. Copy nothing from the images into the repository; describe the stock in our own words.

1. Row 5, the TX filter bank: tie the stock's 13-entry filter table to the band edges it selects on, and LPF80, LPF300 and LPF400 to their entries if the code allows; which expander bits each entry sets (with row 4's low-pass relay driver).
2. Row 18, the expander bits not traced: what writes each (exp 1 bit 14, exp 2 bits 7, 11-13, exp 7 bits 10-12, exp 7 bit 15 with exp 0 bit 2) and when (band, mode, TX, receive).

Update each row in place (what's now known, with its source, and what's left) and add to the "hw-static" section at the end, at most 6 more lines. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hs3-*`, deleted at the end. Commit and push after each step. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
