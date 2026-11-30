# boot-review-2: the runner's changed write rows and the unconditional IWDG refresh

Brief: `docs/briefs/boot-review-2.md`. Read only: here `f7f1308` (diff from `2888676`), fork `d7f141a8` (diff from `a33b0fde`); no code changes, device calls or builds. One local probe: a literal scan and disassembly of the stock sectors 0-9 in the flash backup, files deleted after. Written 30 Nov 2026 07:44 UTC.

## 1. Write rows: same sectors? Yes. Only `0xAAAA` to `IWDG1_KR`? Yes. Can a failed read stop a restore? Yes
- Note. Sectors: `prepare` builds the chunks as before (`split_banks`, `run.py:774-783`); `check_bound` (sectors 1-13, `:329`) runs in `prepare`, `write_cmds` and `check_ops`; the `flash write_image erase` line is unchanged and no flash command was added.
- Note. `IWDG_KICK` is the fixed string `mww 0x58004800 0x0000aaaa` (`:66`); `0x58004800` is `IWDG1_BASE` (`stm32h743xx.h:2176`, `KR` at offset 0), a D3 peripheral, not flash or the flash interface. `check_ops` (`:614`) refuses any `mww` in a write row that isn't exactly that string; read rows refuse it (not in `READ_OPS`).
- **Fix before release.** The reads (`mdw 0x20000000 11`, `mdw 0x2001ff00 4`, `:570`) are in the write session, and openocd stops at the first `-c` command that fails, so a failed read stops a restore before its erase. Unlikely (other rows read the DTCM over the same AP), but the recovery path shouldn't hang on a diagnostic read: give the reads a session of their own whose failure only adds a line. Reads missing from the output with rc 0 stop nothing (`write_before`).
- Note (pre-existing): any openocd failure prints `run restore-app --write`, also for `restore-store` (`:1820-1822`), and now also for a failure before any erase.

## 2. Refresh with the IWDG stopped harmless? Yes, by the key semantics. Window register set anywhere? No
- Note. `0xAAAA` only reloads `RLR` into the counter; only `0xCCCC` starts the IWDG (RM0433 key register, from memory as in boot-fixes-2; the HAL's `IWDG_KEY_RELOAD`, `IWDG_KEY_ENABLE`). `KR` has no update flag to wait on. Untested on this part.
- Note. `WINR` (offset 0x10, `stm32h743xx.h:1113`): no writer in the fork's H7 code (the only IWDG writes are `pmr171_fault.c:29,83-90,111-114`: `KR`, `PR`, `RLR`; `HAL_IWDG_MODULE_ENABLED` off, `stm32h7xx_hal_conf.h:77`), none in `tools/` or `firmware/` here. At its reset value `0x0FFF` the window is off (the counter never exceeds `0xFFF`).
- Note, the stock (a guess from a scan, not a trace): sectors 0-9 hold no word-aligned `0x58004800` or `0x58004810`, no `movw`/`movt` pair for the base, no `0xCCCC` as a literal or `movw` immediate; the one `0x58004800` byte match is at odd address `0x08118EB1` (data). So the stock most likely never starts the IWDG or sets a window. Its SP is `0x2407FFF8` (AXI SRAM, not the DTCM).

## 3. Fork: the boot never writes the start key? Yes. The stretch only with the mark? Yes
- Note. `0xCCCC` only at `pmr171_fault.c:114`, in `Pmr171Fault_Reset` under `#ifndef PMR171_RX_ONLY`. `WdgBoot` (`:93-99`) writes `0xAAAA`, then `wdg_set` (`0x5555`, `PR`, `RLR`, `0xAAAA`) only when `FAULT_WORDS[3]` reads "WDG1"; the other `wdg_set` (`:125`) follows the mark written at `:110`. The receive-only image still never starts it; it now refreshes at boot, each stage and loop pass.
- Note. `pmr171_fault.h` states "a system reset does not stop it" as fact; it is what `iwdg-reset` pass 2 is to show.

## 4. The 7-step plan: safe with the changed rows? Yes. Use the runner at `f7f1308`, not `2888676`
- Before step 3 nothing can have started the IWDG (the guards need `IWDG1_SW` 1; the stock starts none, § 2) and the receive-only image never does, so in steps 2, 3 and 6 the refresh hits a stopped IWDG and the mark can't read "WDG1" (1 in 2^32). The rows add two reads and that one register write; the sectors are the same.
- Step 2 (`restore-store`, stock intact, its sectors blank on this unit) is the new session form's first run: if a read or the refresh fails, openocd stops before the erase, nothing is written and the plan stops. By step 6 the form is proven. `2888676` would give up the record of the heartbeat and DTCM before each write (useful at step 6 after a failed step 4) and gains nothing. Fallback for the docs: if step 6 fails at the reads, restore with `run.py` from `2888676` in a detached worktree.
- **Blocks the receive-only flash, only if `iwdg-reset` runs earlier in the same power-on.** Its pass 2 may leave the IWDG at about 0.5 s with no mark (if a system reset doesn't stop it); each program step then gets 0.5 s, no line warns, and the write is cut off mid-sector. `device-runs.md` runs the reset rows "just before the first flash", and no step says to power off after `iwdg-reset`. Fix: one line in the plan (power off and on after `iwdg-reset`, or run it after step 7); later in code, write rows read `RCC_RSR` and stop on `IWDG1RSTF`.

## 5. `dtcm-reset`: write a test value at `0x2001FF0C`? Yes
- Today the row is conclusive only when the word held something the reset could change; the receive-only image never writes the mark, so before a normal-image fault it proves little. A fourth test word makes pass 1 conclusive now.
- Needs: a fourth value in `DTCM_VALS` (`run.py:62`), not "WDG1" `0x31474457` (write rows would then say power off, and a normal boot would stretch a stopped IWDG); `run_dtcm` compares 4 words; the tests' `DTCM_W`, `DTCM_1`, `DTCM_2` (`test_run.py:671-673`) and the row's text in `device-runs.md`. The allowed writes follow by themselves: `RESET_ALLOWED["dtcm-reset"]` is built from `dtcm_cmds()` (`:283-285`), so boot-fixes-2's "would also need 0x2001FF0C in the reset rows' allowed writes" is moot. Run it before any normal-image fault: after one it overwrites the real mark (cheap now: the fault path already stretched the IWDG, `:125`, and every pass refreshes).

## Docs out of date
- `rx-boot.md:23` "the stock app has both" (the IWDG1 address and key): by the scan in § 2 it has neither in a form code uses. `device-runs.md` § Plan: the power-off after `iwdg-reset` (§ 4).

Verdict: the receive-only flash can use `f7f1308` and `d7f141a8` as they are once the plan says to power off after `iwdg-reset`; nothing here blocks a normal-image flash; split the reads from the restore before release.
