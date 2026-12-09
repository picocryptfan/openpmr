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

## Stored power (power-steps-2, 9 Dec 2026; brief `docs/briefs/power-steps-2.md`; main 578a8a4c, fork ae8c34dd + 810074a1)
- Store: new id `EEPROM_PMR171_PWR_STEPS` 816 (`ui_configuration.h`, FIRST_UNUSED 817), a marker no earlier build wrote. After the load (`ui_configuration.c`, after the VSWR step), marker 0 on a radio in steps: `txpr_power_store_step` (`firmware/txprotect/txprotect.c`) sets TX power to step 1; tune keeps its meaning (old 5 "as TX power" stays, old levels to the step of the same drive: 20, 5, 2, 1, 1); marker 1. A fresh store (defaults) is only marked: its default stays UHSDR's MEDIUM, step 18 (not changed here, for the coordinator). Other models: not marked, levels unchanged.
- Channels: `chanui_power_step` (`firmware/chanui/chanui.c`) 1..5 to steps 1, 1, 2, 5, 20; recall in steps uses it (`pmr171_chanui_glue.c` recall); a save from the VFO stores `chanui_power_from_step` (never above the step); the channel programmer shows "step N" and a turn skips 1 W (same step as min). Other models keep UHSDR's names.
- Brief vs code: CHAN_INFO on the PMR-171 lists no power levels and the channel tags carry no power (`memmap_chan_info`, `memmap.h:44`), so CHAN_INFO and the web channel view had nothing to change; no web test added.
- Tests: test_txprotect `test_power_store_step` (old store values 4, 5, marker 0): `*level` line taken out, 7 FAIL. test_chanui steps block: step label out 4 FAIL; skip-2 out 2 FAIL; old level map back 4 FAIL. test_fmapp's pinned FIRST_UNUSED 816 changed to 817 (the new id).
- Checks: `firmware-pmr171` on fork ae8c34dd rc 0, 38 warnings (2 new: volatile `ts` passed to the store step), layout ok, pins ok, bank 1 71,204 B free; fixed in 810074a1, not rebuilt. ELF of ae8c34dd: `build/flash/power-steps-2-ae8c34dd.elf` (9,517,708 B), not the final code. Host test_txprotect, test_chanui, test_fmapp, test_menuwalk 0 failed (main 578a8a4c). Not run: rx build, panelsim, web, make check test (the rerun on 810074a1 waited 12 min on the build lock and was stopped at the budget).
- Owner's ask (02:29-02:31 UTC, steps only, watt limit beside SWR): not done. Left: UHSDR's five levels and names survive for non-steps models (`radio_management.c` mchf table, `chanui.c:464` names, web `app.js` power_dw paths, 4); where the watt limit rows sit against "SWR trip" (`settings.c:161`) not checked.

## Next
- Run `$CLAUDE_JOB_DIR/tmp/ps2-chain2/chain.sh` (new log folder) on main HEAD + fork 810074a1: both builds (warnings back to 36), web, panelsim, make check test; then the owner's steps-only and watt-limit-group job.

## Steps only (power-steps-3, 9 Dec 2026; brief `docs/briefs/power-steps-3.md`; main a5333716 + 6b1197b1, fork fd7ec175)
- Brief vs the owner: steps are 1-25, not 1-20 (the owner, after 02:31 UTC: "Do one to 25"). Step 25 is the stock's top drive: A 2 row x 0.55 x S/25, capped 0.55 (`eepromcal.c:515`); range 1 held at 12 (`eepromcal.c:488`, 12/25 under the stock's 10/20); A 3 takes B at S = step x sdiv / 25 rounded down. Fold-back to step 1 unchanged.
- Steps on the whole family: `eepromcal_power_steps` (`eepromcal.c:491`), a table by model id, 1 for models 0-7 and a model not read; fork `pmr171_eepromcal_glue.c:45` uses it (was: only a read model 6, so an unread board fell back to FULL/5W/2W/1W/0.5W). UHSDR's levels stay for other UHSDR boards (not PMR171_BOARD builds). `PMR171_POWER_STEPS` 25, levels 0-24, tune "as TX power" 25 (`radio_management.h:105,124`).
- Everywhere the step is set: CAT 0x28 S0 x 25/20, S1 x 25/10 held at 12 (`cat_dispatch.c:410`); Settings Tune power "25".."1", row 313 0-25 (`settings.c:172`); channel programmer: the five stored slots show steps 1, 2, 6, 25 (`chanui.c:163`); link STATE_SET bit 5 held to 1-25 (`docs/protocol.md`); web "Power step, 1-25", max 25 (`app.js:222,263`).
- A store from power-steps-2's 1-20 builds (none released; the test radio runs master, whose store has no marker): marker 816 = 1, so `txpr_power_store_step` (`txprotect.c:256`) sets TX power to step 1 and the tune step to the same drive rounded down (old x 25/20), "as TX power" kept; marker becomes 2. A master store (marker 0): step 1, as before. Default chosen: a fresh store keeps UHSDR's level 2, which is now step 23 (was 18): for the coordinator.
- Fresh-store default (the owner, 9 Dec 2026: "Yes to your power recommendations"): step 5 on the family (`txpr_power_fresh`, `txprotect.c`; fork `ui_configuration.c` defaults branch), main a6420994, fork d1b06f50; test_txprotect "fresh store" fails with the level line taken out (1 failed), passes with it; rows check 0 failing. Step 25 stays the stock's full drive.
- Watt limit: rows 672-674 now directly after the SWR trip (426) in group 2, before the TX timer (`settings.c:164`, `settings.h:77`); ids unchanged; meaning unchanged (a trip).
- `tools/settings-rows-check.py`: marker 816 (from power-steps-2, never checked) put on INTERNAL, with its line in `development/hidden-settings.md`.
- Tests, each failing with its edit taken out: test_eepromcal steps 1-25 (STEPS 20, range-1 top 10 back: 81 failed), model table (old model-6 rule back: 8 failed); test_cat 0x28 (old formula: 3); test_txprotect 1-20 store (branch out: 4); test_chanui (old map: 4); test_settings watt rows after SWR (TX timer back between: 1). Changed with the meaning: test_settings tune range 0-25 and labels; panelsim pwrstep's lowest level is 24.
- Checks: builds and panelsim on main bc6853b2 + fork fd7ec175 (later main commits: the rows check script and docs). `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok, bank 1 70,884 B free (floor 65,536); ELF `/home/user/Work/pmr171-open-source/build/flash/power-steps-fd7ec175.elf` (9,520,424 B, exists). `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, pins ok, bank 1 137,456 B free. `node --test web/test/` rc 0, 269/269. Panelsim rc 0, 117 scenes pass, `pwrstep` among them, 0 host warnings. `make -s -C firmware check test FLASH_SRC=/nonexistent` on main 9823bc72 + fork fd7ec175: rc 0, 0 FAIL lines, 0 nonzero failed counts (the run on bc6853b2 failed only check-rows, on marker 816, fixed in 6b1197b1).
- Not done: a channel holds only UHSDR's five slots (shown as steps 1, 2, 6, 25), not any step 1-25: that needs a channel record change. The web channel bulk edit's "power W" option (`web/index.html:360`) not checked.

## Next
- A channel that holds any step 1-25 needs a channel record change. Check the web bulk edit's "power W" option. Then a device check of the steps and the Settings order (no key-up in this job).
