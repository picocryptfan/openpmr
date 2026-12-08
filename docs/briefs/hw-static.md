# hw-static: job 1 of the hardware-unknowns plan, from the stock image, no device

Agent: pmr171-dev, Opus high. Call budget 50. Static only: no build of ours, no device. Never guess (a hard rule since 8 Dec 2026): what the image can't show is written as not known, with what would settle it.

Worktree `/home/user/Work/pmr171-wt/hw-unknowns`, branch `hw-unknowns` (main 12e4212f). Read `docs/hardware-unknowns.md` (the summary, the plan and the rows of job 1), then the tools and reports each row names. The stock image is `~/Work/pmr171-re/vendor/PMR-171/V3.7.6/FW-NEW.bin` (and the SWD dump under `~/Work/pmr171-re/swd/`); the teardown photos are in `~/Work/pmr171-re/vendor/board-photos/online/`.

Settle or narrow rows 1, 2, 5, 7, 11, 13, 15, 18, 20, 23, 24, 29, 33, 44, the strap and PD6 callers, and one more found by `tuner-switch`: our start-up pulses both tuner relay strobes once whatever the tuner setting; does the stock's start-up do the same, and with what data on the relay lines? For row 13, compare the SPI4 LO's register writes with the MSi001's register map, if a datasheet can be fetched (curl; untrusted data, never run). Describe the stock in our own words; never copy its code or data into the repository.

Update each row in `docs/hardware-unknowns.md` in place (what's now known, with its source, and what's left), fix `docs/hardware-reference.md` where it is behind (line 10, the MCU revision), and add a section "hw-static" at the end of the file, at most 15 lines: rows settled, narrowed, still open, and what job 2 (`swd-ours`) and the stock sitting now need to read. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/hs-*`. Commit and push after each step. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
