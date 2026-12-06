# settings-move-5-review

Review of main `1110cc4a..c9e125f4` (js8 skipped) and fork `4e68929e..74a4c5e4`, 06 Dec 2026 12:41 UTC. Read only: no build, no device.

## Findings

1. Fix soon. `tools/panelsim/main/sim_main.c:281` does not count the LO update. The CW pitch setter (`pmr171_uiapps_glue.c:385`) calls `UiDriver_FrequencyUpdateLOandDisplay(false)` in CW as UHSDR did, but no stub counts it, so the check still passes with the call dropped. In CW the TX offset and display would then keep the old pitch until the next tune. Fix: a counting hook for the LO update and `!= (m && r == ST_R_CW_PITCH)` beside the softdds and decoder counts.
2. Minor. `tx_ids` (`pmr171_menu_glue.c:31`, `:33`) is not complete: `CONFIG_TX_DISABLE`, `CONFIG_PMR171_TX_RANGE`, `CONFIG_PMR171_REGION` and `CONFIG_VSWR_PROTECTION_THRESHOLD` have had no menu item since fork 097c09b7. `tx_ids` is matched only against menu items it walks (`:261`), so these four are dead, like the model id this branch removed. `firmware/test/test_menuwalk.c:44` still pins the last one. Fix: drop the four and the pin. Their UHSDR cases in `ui_menu.c` look dead as well (no other caller found), which is bank 1 room for a later job.
3. Minor, cosmetic. `firmware/test/test_settings.c:90`: the "TX lock, TX range, Region and the SWR trip" comment now sits above `test_model_name` instead of `test_tx`, and the flag line in `test_tx` has two comments run together. Fix: move the comment back down.

## Checked, no finding

- Model names: `st_model_name` returns `Pmr171_ModelName(id)` for ids 0 to 7 and NULL above that, so "not set" (8) and unknown ids get no name. The weak host default names none. The name is keyed by model id only. The only board row (`rfp_board.c:8`, model 6, variant 2) is "PMR-171", which matches. The PMR-171 name is no longer written into the table. The count is still 9, `lo` and `hi` are 0 and 8, and the setter is unchanged. SET_DESC (`st_desc`) and SET_TEXT (`st_text`, `pmr171_menu_glue.c:221`) both go through `st_opt`, so they give the same names for any name up to 29 characters (SET_TEXT's 33-byte buffer). Note: the PMR-171's name also lives in `rfp_board.c:8`, so a TBR-119 or Q900 id later needs a row in both tables.
- CW rows: the store ids (13, 14, 388, 80, 15, 88, 89), ranges and step match `ui_configuration.c:152-182` and the removed cases, and the defaults stay with UHSDR's config table. Pitch's 2000 Hz is `CW_SIDETONE_FREQ_MAX` under `PMR171_BOARD`; UHSDR's menu allowed `MAX*10`, which the config load clamped anyway. The side effects match the removed cases, gated on CW the same way: speed and weight run `CwGen_SetSpeed` and the encoder display, pitch runs softdds, the LO and the decoder filter, sidetone level runs the encoder display, and keyer mode, paddles and delay only set the value. Pitch and delay carry `ST_F_TX`, so the panel (`pmr171_uiapps_glue.c:331`) and the link (`menuwalk.c:253`) refuse them while transmitting, which is stricter than UHSDR. The other five may change mid-transmission, as UHSDR's menu and encoders allowed. Unlike UHSDR's `var_change`, a write of an unchanged value runs the side effects again, as the edge rows already do. That is harmless.
- Minor fixes: the `test_menuwalk` sentinel loop (`:227`) is right, and the loop at `:156` has no sentinel. The removed edge `_min`/`_def` arrays have no references left. The SetEdges CW check fails in either direction of a fixed argument.
- Tests: reading the code, each new panelsim check fails if its side effect, its CW gate or the band pull write is dropped, except the LO update (finding 1). None of them was run failing (the report says so).
- Room: `origin/master` (1110cc4a) and `origin/pmr171` (4e68929e) have no commits outside the branch, so the merge leaves bank 1 at 70,188 B and sectors 8-9 at 44,643 B.

## Verdict

Merge. Findings 1 and 2 can go in the next settings-move job.
