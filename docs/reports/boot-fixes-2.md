# boot-fixes-2: the IWDG refresh after a fault, and write rows after a fault

Brief: `docs/briefs/boot-fixes-2.md`. No device calls. Fork `d7f141a8`; here `439c1c4` (test), `49c8931` (runner), docs in the commit after.

## Items
1. **Refresh without the two conditions** (fork `d7f141a8`, test `439c1c4`). `Pmr171Fault_WdgBoot` and `Pmr171Fault_WdgKick` write the refresh key (`KR = 0xAAAA`) every time; the stretch (`wdg_set`, /256) only with the "WDG1" mark; the `LSIRDY` condition is gone, and `wdg_on` with it. The start key is still written only in `Pmr171Fault_Reset`. Reference relied on: RM0433's IWDG key register (0xAAAA reloads the counter, only 0xCCCC starts it), as the HAL's `IWDG_KEY_RELOAD` and `IWDG_KEY_ENABLE` name them; the manual isn't on this machine, so that part is from memory. Tests (`test_fault.c`): t_wdg_boot (no mark: refresh, PR and RLR untouched; mark with `LSIRDY` 0: refresh and stretch; capped waits), t_no_start_key (a search of the copied source: one `= 0xCCCC`, inside `Pmr171Fault_Reset`; the stub keeps only the last key, so a search is the only way to see every write). t_wdg_boot fails on the old code (line 66: no refresh without the mark).
2. **Write rows after a fault** (`49c8931`). `write_cmds`: `init`, `reset halt`, `mdw 0x20000000 11`, `mdw 0x2001ff00 4`, then per bank part `mww 0x58004800 0x0000aaaa` just before `flash write_image erase`. `decode_write` saves both reads in the run's record (and the summary), says when the mark reads "WDG1", and then ends with "power the radio off and on now" (also after a failed write). No refusal added. `check_ops` allows only that one `mww` in a write row. Tests: test_write_rows_read_refresh_then_program (3 rows: reads first, a refresh right before each program step, no other `mww`), test_write_rows_after_fault (3 rows: not refused, record holds the heartbeat, fault record and mark, last line power-cycle), test_write_row_failure_after_fault, test_write_rows_send_only_the_refresh; the dry-run lists updated. They fail on the old code by construction (no reads, no refresh); not rerun on it.
3. **The two device facts** (`49c8931`). `dtcm-reset` reads `0x2001FF0C` after the halt and again in a 4-word read after the reset, each pass, and prints "kept" or "CHANGED" (not part of the verdict). Brief vs need: the brief says reads only, so the row writes no test value there; it is conclusive only when the word held something the reset could change (after a fault it holds the mark). Writing a test value would also need `0x2001FF0C` in the reset rows' allowed writes: left to the coordinator. `iwdg-reset` pass 2 reads `RCC_CSR` (`0x58024474`) after the start key and again after the reset, and prints `LSIRDY`. Tests: test_dtcm_reset_reads_mark_word, test_iwdg_reset_reads_csr, the reset-row command lists updated.
4. **Docs**: `rx-boot.md` stage list and IWDG sentence; `device-runs.md` heartbeat row (11 words, stages `0x10`-`0x18`, IPSR, core reads), `dtcm-reset` and `iwdg-reset` rows, the write session, the rx-boot plan's stage list, and the note: after a fault, power off before the stock bootloader's update mode or the boot test image.

## Checks
All on fork `d7f141a8`, here `b3d845f`:
- `make -C firmware check test`: exit 0, fault 4/4. `pytest -q tools/swd`: 121 passed.
- `tools/build-uhsdr.sh` `firmware-pmr171`, `-rx`, `-negtest`, one at a time: each rc 0, 37 warnings, 0 errors; layout negative test names Rogue_Direct and Rogue_Inline. Build folder deleted after.

## Warnings for the review
- A refresh write to a stopped IWDG with the LSI off: assumed harmless (APB write to `KR`, no LSI needed to accept it); not checked on the part.
- With a stale mark (1 in 2^32 after power-on) `wdg_set` still writes `PR` and `RLR` to a stopped IWDG: as before, capped waits only.
- The write rows' refresh is sent while the core is halted (IWDG frozen by openocd's `DBGMCU` setting); a reload while frozen is assumed to take effect.
- `verify_image` also runs a loader on the core (a checksum); it follows the program step, covered by the same refresh (restore-app took 15.7 s with both parts).

## Untested until a device run
- The refresh and stretch at boot after a real fault; whether `0x2001FF0C` survives the stock bootloader (`dtcm-reset`, best run after a fault, when the word holds the mark); `LSIRDY` with only the IWDG holding the LSI (`iwdg-reset`); a write row with the IWDG running.

## Docs out of date
- None found beyond those fixed.

## Next
Review boot-fixes-2; then the device rows `dtcm-reset` and `iwdg-reset` with the owner.
