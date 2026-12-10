# cat25-regionx: CAT 0x25 and branch X's region (10 Dec 2026)
Brief `docs/briefs/cat25-regionx.md`. Branch `cat25-regionx` in both repositories. No device, no flash write, no key-up.

## 1. Branch X's region from ours' plan (main 7e895ebc, fork 6d5d7af8)
- `txsw_region_stock(model, plan)` (`firmware/txswitch/txswitch.c`): id 63 3 and 5 give 0 (ALL), as the stock's start-up forces (stock-377-5 § 1, V3.7.2 `0x0804a274`-`0x0804a29a`); plan 0-4 kept (ours' `EEPROMCAL_PLAN_*` 0-3 are the stock's numbers; a `_Static_assert` in the fork glue holds that); above 4 `TXSW_REGION_NONE`.
- Fork `exp2_code` passes `txsw_region_stock(v.b, Pmr171EepromCal_Plan())` in place of `TXSW_REGION_NONE`: branch X's index 14-15 is now decided (bits 1, 4 for ALL; bits 1, 3 for ITU_R1-3), not refused. No other key-up value changed; the `PMR171_VU_CONFIRM` refusal and the other key-up checks are untouched.
- AIR: ours has no AIR plan (`eepromcal.h`), so `Pmr171EepromCal_Plan()` never gives 4; ours' unknown region gives ALL (`pmr171_eepromcal_glue.c` `default:`). Whether ours' NONE should act as ALL is the owner's region rules, as stock-377-5 § 1 says; not decided here.
- The forced ids never take branch X (it needs id 63 <= 2), so the forcing changes no exp 2 code today; it is tested on `txsw_region_stock` itself. Ours' `Pmr171EepromCal_BandIndex` still walks ours' plan for id 63 3 and 5, where the stock walks ALL's list: not changed (band index, outside this brief), not known to matter for exp 2 (V3 and default branches ignore the index).
- Host tests (`test_txswitch`): plan 0-4 kept, ids 3 and 5 forced at every plan, plan 5 and 0xfe not known; branch X at ids 0-2, plans 0-4, index 12-16; V3 and default unchanged by plan. Mutants, each failing: forcing line out (10 fails), 3 only, 5 only, AIR line out, plan line to 0, region 0 and region 4 terms out, the not-known refusal out.

## 2. CAT 0x25 (main 21126869, fork c70ad9ef, docs ab3453ea)
- Dispatcher: d0 0 both, 1 scope only, 2 waterfall only to a new `spec_type` op; 3 (off) and above nothing, since ours has no layout without both (the stock answers echo, so ours does). In TX too: stock-377-5 § 3's range names no TX check. Echo always.
- Fork: `glue_spec_type` sets the layout through Settings' row (`Pmr171UiApps_RowSet(ST_R_LAYOUT, ...)`, config id 561, saved as that row is) with `mv_disp_by_spec` (`firmware/mainview/mainview.h`): 1 spectrum only, 2 waterfall only, 0 keeps a layout showing both (1/3, 2/5, 1/2), else 2/5, the default. The CAT glue is not in panelsim: no stub needed.
- Host tests: `test_cat` (0-2 set, 3 and 0xff not, TX, echo each time, 0x42's op not reached), `test_mainview` (every layout by every type). Mutants, each failing: the `<= 2` bound to 3, the call out, the `break` out (falls into 0x42), each line of `mv_disp_by_spec`.
- Docs: `cat-unknown.md` row 0x25 (meaning, d0 3 corrected, ours) and `docs/stock-firmware.md`'s CAT line. stock-377-5 (fea99579, not merged here) edits the same `stock-firmware.md` line: a merge conflict to expect.

## Checks
- Host, final code: test_txswitch, test_txswitch_fill, test_keyup_ops, test_cat, test_mainview all pass (each under `tools/capped.sh`).
- Builds through `tools/build-uhsdr.sh` on main 21126869, fork c70ad9ef: `firmware-pmr171` rc 0, warnings 36, errors 0, flash guard 59/0 failed, layout, eeprom and nor checks ok, bank 1 71800 B free; `firmware-pmr171-rx` rc 0, warnings 36, errors 0, layout, legacy, eeprom and pins ok, bank 1 146460 B free.
- Not run here (the coordinator's): full `make check test`, panelsim.

## Seen, not changed
- `cat_dispatch.h`: the `region` op's comment ("0x54: sets the region ...") sits after `chan_mode`'s line, since c38e9f19.

## Next
- Merge both branches; expect the `docs/stock-firmware.md` CAT line to conflict with stock-377-5's edit.
