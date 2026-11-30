# flash-checks: runner rows for chanstore-reread's device checks

Brief: `docs/briefs/flash-checks.md`. Branch `flash-checks`. No device calls; everything below ran against the stand-in.

## Done
- Code, commit f81b4b6 (`tools/swd/run.py`, `standin_openocd.py`, `test_run.py`); docs in their own commit (`docs/device-runs.md`).
- Guard: the guard line prints `IWDG1_SW` (OPTSR bit 4) and `SWAP_BANK` (bit 31). `restore-app`, `flash-boot-test` and the three reset rows refuse (exit 2, after the guard session only) unless they read 1 and 0. Read rows still run.
- `verify-store`: one `dump_image` of `0x08140000`, `0xC0000` bytes; each sector 10-15 against the backup. Summary: `sector N: match` or `differs`, no bytes or hashes; the record keeps both hashes per sector. Exit 0 all six match, 3 any differ, 1 a read error. Needs RDP level 0 and the backup's recorded hash check (records it if absent, as `verify-app` does).
- `dtcm-reset --reset` (check 3): pass 1 reads the vector at `0x08020004`, halts, writes the three words, `reset run`, 3 s, halt, reads them, resumes. If they differ, pass 2 sets `bp <vector-1> 2 hw`, the same writes and reset, halt, `reg pc`, the read, `rbp`, resume. Exit 0 kept over the reset, or kept up to the app's entry (pc at the vector); 3 changed before the entry, pc elsewhere, or a vector outside sectors 1-9 (pass 2 not run).
- `iwdg-reset --reset` (check 4): per pass halt, RMVF set then clear (`mww 0x580244d0 0x00010000`, then `0`), pass 2 only `mww 0x58004800 0xcccc`, `mww 0xe000ed0c 0x05fa0004`, 3 s, `mdw 0x580244d0`, halt, resume. Pass 1 stops (exit 3) on bit 26 set or `SFTRSTF` clear. Exit 0 both passes `SFTRSTF` set and `IWDG1RSTF` clear.
- `fault-ignore --reset` (check 5): halt, CFSR read, the two `mwh`, `reg r1 0x00200000`, `reg faultmask 1`, `mmw 0xe000ed14 0x100 0`, `reg pc 0x24070000`, `step`, `reg pc`, CFSR and BFAR reads, `reset run`. Exit 0 pc `0x24070002` (and says whether CFSR's bus-fault bits rose); 3 otherwise (lockup named).
- Refusals for each reset row (exit 2, no session): no `--reset`; `--write`; a file argument; `--reset` on any other row; RDP level not 0 (after the guards). Each session's commands must be exactly the row's own list; the breakpoint only at an even address in sectors 1-9. Exit 1 if openocd fails partway, telling the owner to run `probe` and power-cycle if the stock isn't running.

## Defaults I chose
- The IWDG1_SW/SWAP_BANK guard and the RDP level 0 need also cover the reset rows (the brief names only write rows): check 4 means nothing with a hardware watchdog, and check 3 reads flash.
- Additions beyond the report's steps, all reads or debug-state only: check 3 and 4 end with halt (a no-op if halted) and resume, so the stock is running whatever state the reset left (openocd itself clears C_HALT before a `reset run`, which suggests a raw AIRCR reset can leave the core halted). Check 5 also reads CFSR before the step (to tell stale bits from new ones) and BFAR after. The report's `reset` is sent as `reset run` (the same command).
- `dtcm-reset` pass 2 reads its vector from the device in pass 1, as the report gives it, not from the backup.

## Tests on f81b4b6
- `tools/swd`: 75 passed (53 before, 22 new). `pmr171`: 32 passed. `--help` for each new row with no openocd on PATH: exit 0.

## Open, for the device run (guesses, not checked on the chip)
- The AIRCR `mww` in `iwdg-reset` may come back as an ST-Link error as the chip resets; the row then exits 1 though the reset happened. Read the record.
- `fault-ignore` assumes the stock's MPU lets the core run from `0x24070000`; if not, the step faults another way (pc not `0x24070002`) and `reset run` brings the stock back.

## Next
Coordinator: merge, run `verify-store`, then the three `--reset` rows with the owner at the radio just before the flash.
