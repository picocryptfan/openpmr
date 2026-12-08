# tx-static: the stock's mic PTT pin and its whole key/unkey sequence, from the image, ready to copy

Agent: pmr171-dev, Opus high (TX path, the stock image). Call budget 55, hard: 40 for the trace, 15 for the docs and the report. Static only: no device, no `openocd`, no USB serial port, no key-up, no firmware code. Never guess (a hard rule since 8 Dec 2026): each fact with its image address, or "not known" with the read that would settle it. Past about 150k tokens of context: commit, push what you have, stop.

## Why

Test.8 can't transmit: the mic PTT isn't read and `Board_EnableTXSignalPath` is a stub on the PMR-171 (`docs/reports/ptt-trace.md` on branch `ptt-trace`: `git show origin/ptt-trace:docs/reports/ptt-trace.md`). The next build must key exactly as the stock does. The owner is away; the stock TX sitting (hardware-unknowns plan item 5) comes when they're back, so everything the image can tell us is wanted first, to keep that sitting short.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-static`, branch `tx-static` (main and fork from `tools/wt-new.sh`). Read by search and ranges: `docs/hardware-reference.md` ("TX/RX sequence", the interrupt inputs, the expanders, the DAC), `docs/pin-map.md` (PC2, PB8, PA10, PG10, PB1, PA9, PB12, PB9), `docs/hardware-unknowns.md` rows 1, 2, 3, 8, 9, 34 and the "hw-static" section (how the stock image is traced: the SWD dump `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, read only, never committed; the tools earlier static jobs used), `docs/stock-firmware.md` (PTT, the `.` key, TOT, the SWR trip).

## What to find

1. **The mic PTT**: which pin (the EXTI callback that reaches the PTT handler `0x080473e8`), active level, pull, debounce, and which pins are the paddle dit and dah; how the `.` key's carrier and the link's PTT reach the same handler.
2. **Key-up, step by step, in order**: every GPIO write (PB1, PA9 and the band check that picks between them, PB12, PB9, any other), every expander write (exp 1 bits 2, 3, 7; exp 2 bits 3, 4; the exp 5/6 routine's relays and strobes; their values per band), the DAC writes (PA bias, drive), the codec and audio path changes, the frequency set, any delay or wait between steps, and what checks run first (TX protection, SWR, TOT). Then unkey the same way, and the SWR trip's own unkey.
3. **What only the TX sitting can settle**: per unknown, the exact SWD read on the running stock (RAM addresses of the expander caches, GPIO ODR registers, DAC registers, the state byte for TX) and when (before, during, after a key-up), as a list a runner can execute; mark which are needed before our first key-up and which can wait.
4. Our side: which UHSDR functions in the fork (`Board_EnableTXSignalPath`, `RadioManagement_SwitchTxRx`, the expander glue, the PA bias DAC glue) would carry each step, in a table: stock step, image address, our function, file:line, what's missing.

Update `docs/hardware-unknowns.md` rows 1, 2, 3, 8, 9, 34 in place and add the mic PTT as a new row if it isn't one; write the sequence into `docs/hardware-reference.md` "TX/RX sequence" (our own words, image addresses, no copied code). Report `docs/reports/tx-static.md`, at most 35 lines: the PTT pin with its evidence, the key/unkey sequence table, what's left for the sitting with the read list, the job plan (`ptt-pin`, `tx-switch`, the sitting runner). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/txs-*`, deleted at the end. Commit and push after each step. Hand back at most 5 lines. Written 8 Dec 2026 by the coordinator.
