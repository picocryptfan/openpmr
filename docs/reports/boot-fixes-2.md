# boot-fixes-2: the IWDG refresh after a fault, and write rows after a fault

Brief: `docs/briefs/boot-fixes-2.md`. No device calls.

## Items
1. **Refresh without the two conditions** (fork, see Commits). `Pmr171Fault_WdgBoot` and `Pmr171Fault_WdgKick` write the refresh key (`KR = 0xAAAA`) every time; the stretch (`wdg_set`, /256) only with the "WDG1" mark; the `LSIRDY` condition is gone. Reference: RM0433's IWDG key register (0xAAAA reloads, only 0xCCCC starts) and the HAL's `IWDG_KEY_RELOAD`/`IWDG_KEY_ENABLE`; the manual isn't on this machine, so that's from memory and the HAL names. Tests: `test_fault.c` t_wdg_boot (no mark: refresh only, PR and RLR untouched; mark with `LSIRDY` 0: refresh and stretch), t_no_start_key (a search of the source: one `= 0xCCCC`, inside `Pmr171Fault_Reset`). t_wdg_boot fails on the old code (line 66, no refresh without the mark).

## Next
Item 2 (write rows), item 3 (`dtcm-reset`, `iwdg-reset` reads), item 4 (docs), checks.
