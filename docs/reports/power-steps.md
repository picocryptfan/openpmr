# power-steps: the power setting as steps 1-20 (9 Dec 2026)

Brief `docs/briefs/power-steps.md`. Main `power-steps`, fork `power-steps` (f16235d1).

## What changed
- Drive (`firmware/eepromcal/eepromcal.c` `eepromcal_hfp_stepmax`, `eepromcal_hfp_step`, `eepromcal_hfp_factor`): A 2 (this radio) row/100 x 0.55 x step/20, capped 0.55; the step held at 20 (range 0) or 10 (range 1, the stock's top S1 5 of /10). A 3 and up: B at the stock's S (the step, or step/2 rounded down on range 1). Step 0 or past 20 refused.
- Fork `ui/radio_management.c`: on the PMR-171 (`Pmr171EepromCal_PowerSteps`: the board's model, else the TX row's) a 20-level table, level = 20 - step, mW 0 (no watts); `RadioManagement_PowerLevels/PowerLevelMin/PowerStepSet/PowerStep`. AM keeps UHSDR's AM limit as the step it gave before (max_am_power / 1000 = step 2). Other models keep UHSDR's five levels. `PA_LEVEL_TUNE_KEEP_CURRENT` is 20 on PMR171_BOARD.
- Fold-back (`pmr171_txprotect_glue.c:172`), tuner and SWR sweep's lowest level: `RadioManagement_PowerLevelMin()`, step 1 on the PMR-171.
- Screen (`pmr171_mainview_glue.c`, `mv_fmt_pstep`): "PA L 7"; when range 1 (or AM) holds it lower, the step in effect, then the step set in brackets ("PA L 10 (15)"), and the power counts as modified. Settings: Tune power lists "20" to "1" and "as TX power" (`firmware/settings/settings.c:43`, row 313 0-20); its help says steps are not watts.
- VHF/UHF: the step is stored and shown the same and does nothing there: the factor stays UHSDR's at its lowest level (0.5 W), and the key-up stays refused until confirmed.
- CAT 0x28 (`cat_power_step`, `pmr171_cat_glue.c` CAT_POWER_LEVEL), decode from `docs/reports/bw-cat-trace.md` § 3: range 0 S0 = clamp(d0/5, 0, 20) is the step; range 1 S1 = clamp(d0/10, 0, 10) of /10 is step 2 x S1, held at 10. The stock's 0 (no drive) is step 1. 0x2C unchanged.
- Link, protocol 1.6 by the minor-version rule (a new field at the end): STATE ends with u8 power step, sent only by a radio in steps; STATE_SET bit 5 (0x20) u8 step, held to 1-20. power_dw keeps its meaning (UHSDR's level mW / 100; 0 on the steps table, as UHSDR's FULL); a radio in steps ignores bit 4. Web app: the power box reads "Power step, 1-20" and sends the step when STATE carries one.
- `txsw_cal_check_t.hf_pf[5]` (bytes 52-71, size 72, magic TXC1): factors at steps 1, 5, 10, 15, 20 at 14.2 MHz (`pmr171_txcal_check`) and 7.1 MHz (`pmr171_txcal_check40`), -1 refused.
- Docs: `docs/protocol.md` 1.6, `development/hidden-settings.md` (UHSDR's watt levels hidden on the PMR-171).

## Tests (each failed with its code taken out, in a copy, then restored)
- test_eepromcal (steps 1-20 on both ranges, caps, A 3): range-1 hold removed, 12 FAIL. test_cat (0x28 both ranges): range-1 hold removed, 1 FAIL. test_oproto (STATE step, STATE_SET bit 5): STATE's step write removed, 2 FAIL. test_mainview: bracket form removed, 1 FAIL. test_settings (tune labels): old labels back, 46 FAIL. Web `power-step.test.js`: STATE's step decode removed, 1 fail. test_txprotect: txpr_step on 20 levels folds to 19 (step 1) and back (generic code, not taken out). Panelsim `pwrstep`: steps on, step 7, 20 levels, lowest 19, "PA L 7".
- Tests changed with the meaning: test_eepromcal's mW-to-S and range-1 S1 checks are now steps; "unknown mask bit" is 0x40 (was 0x20) in test_oproto and the web test; OPROTO_MINOR 6; test_settings tune row 0-20.

## Checks (chain on main 742746fd + fork f16235d1; later main commits are web and docs only)
- `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok, bank 1 71,884 B free (floor 65,536). ELF `/home/user/Work/pmr171-open-source/build/flash/power-steps-f16235d1.elf` (9,512,548 B, exists), `pmr171_txcal_check` 0x24054f28.
- `node --test web/test/` rc 0, 269/269 (main b945923c).
- `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, pins ok, bank 1 138,296 B free.
- panelsim rc 0, 117 scenes ok, `pwrstep` among them (0 host or new fork warnings).
- `make -s -C firmware check test FLASH_SRC=/nonexistent` rc 0, no FAIL line, no nonzero "failed" count.

## Next
- A saved level from an earlier build reads as another step (level 4, 0.5W, becomes step 16; tune 5 becomes step 15) if the config persists on this radio: not checked.
- CHAN_INFO's power list and channel power are still UHSDR's levels; on other models (TBR-119, Q900) the Tune power labels would read as steps. Both for a later job.

## Stored power (power-steps-2, in progress)
- Code: main 578a8a4c, fork ae8c34dd. Take-outs done (A txprotect 7 FAIL, B chanui label 4, C skip-2 2, D old map 4).
- Next: the chain `$CLAUDE_JOB_DIR/tmp/ps2-chain/chain.sh` (started 02:10Z), then this section's final text.
