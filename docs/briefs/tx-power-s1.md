# tx-power-s1: the scripts for sitting 1 of the TX power plan (prepared and dry-run, no device)

Agent: pmr171-dev, Opus high (scripts that key the radio). Call budget 70, hard: 12 for reading, 40 for the scripts and their tests, 18 for dry runs and the report. No device in this job: another job holds the radio. Never guess (a hard rule since 8 Dec 2026): every address with its source. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026, of sitting 1 (the coordinator alone at the radio, SWD swaps between the stock and ours, key-ups at 0.3 W or less with the ST-Link on): "Yes do what you need to do". The plan is `docs/tx-power-plan.md` (this branch: § 2 rows 2-7 and 16, § 4 phase 1); the reads are `docs/reports/tx-power-b.md` § 4; the readings so far `docs/reports/tx-power-a.md`.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-power-s1`, branch `tx-power-s1` (main only). The existing scripts, local and never committed: `/home/user/.claude/jobs/8d7d82b5/tmp/txself/` (ours: `txself3.py`, `ssbtest.sh`, `dec_pa9.py`, `swd_pa9.tcl`), `/home/user/.claude/jobs/8d7d82b5/tmp/sit/` (the stock: `stocksit.py`, `test_stocksit.py`, `summ.py`), `/home/user/.claude/jobs/8d7d82b5/tmp/startcheck.sh`. Copy what you need into `/home/user/.claude/jobs/8d7d82b5/tmp/s1/` and work there; the originals stay as they are. Read `docs/device-runs.md` § Guards and the paragraphs on RAM settings and the ST-Link.

## What to write
Scripts in `tmp/s1/`, each row one command that the coordinator runs later in one call, writing its evidence to its own file under `tmp/s1/logs/`:
1. **R, receive reads** (either firmware, `--fw ours|stock`): every address in tx-power-b § 4 for that firmware in one openocd session, core running, plus the GPIO ports A-K (MODER, IDR, ODR) and the expander caches; out as `name value` lines. Ours' addresses from `/home/user/Work/rc/1.0-beta1-test.9/fw.1.elf` (the radio runs it), checked by `nm` or `gdb`, not copied by hand.
2. **Q, keyed at a quarter** (either firmware): 40 m, 7.165 MHz, FM by CAT, 2 s, every stop of today's scripts on; during the key-up the same reads as R as often as SWD allows, and the DMA buffer's peak I and Q (ours `0x30000000`, 0x400 B; the stock's from its stream's M0AR/M1AR read in R).
3. **L, the ladder** (either firmware): from a quarter of FULL's drive up in steps of 1/20 (ours by power step, the stock by its setting on range 0), 2 s each: raw forward and reflected, the radio's own watts and SWR, the DMA peak, ours' supply voltage. It stops for good at the first of: 0.3 W forward on the radio's own meter, SWR over 2.5, a SWD error or stale reads, an unkey not verified.
4. **V, the stock's V/UHF values** in receive only (tx-power-b § 4 row 16): no key.
5. **Swap**: to the stock by `tools/swd/run.py restore-all --write`, to ours by `flash-boot-test /home/user/Work/rc/1.0-beta1-test.9/fw.1.elf --write`, then the start checks (`startcheck.sh`; on ours a restart until the store is valid and the calibration imported). Before any stock CAT: the stock's key-on-RTS (`ts+0x297`) set to 0 in RAM and read back. Before ours keys: TX lock 0 and the HF watt limit 5 W in RAM; after the row both put back, a CAT change so a save follows, a restart, and both read back (device-runs).
6. **Compare**: one script that takes the R, Q and L files of both firmwares and prints the differences that matter (avenues 2-7) as a short table.

Every key-up: 40 m only, inside the band, into the antenna through the tuner, never above 0.3 W on the radio's meter. `--dry` on every row prints its openocd commands and CAT frames and touches nothing.

## Tests
In `tmp/s1/`: the ladder's stop rule on made-up readings (each stop taken out makes its test fail), the parsers, the compare script on made-up files. All pass; the count in the report.

## Leave alone
The repository except this brief and your report; the original scripts; no device, no `openocd` against the radio, no serial port, no key-up. Scratch only under `tmp/s1/`.

## Report
`docs/reports/tx-power-s1.md`, at most 20 lines: each row's command line, what it reads, its stops, the tests, the dry runs' output size, what the coordinator runs in what order. Commit and push branch `tx-power-s1`. Hand back at most 4 lines.
