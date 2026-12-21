# sitting-22dec: one image for the owner's next radio sitting (21 Dec 2026)

Branch `sitting-22dec`, from master `1e030df4`. No pull request (the brief). No radio, no firmware build: the coordinator builds.

## What's in
All ten branches, merged in the brief's order, each a merge commit:
tune-fix (#208) `b6781adb`, keys-fix (#213) `830b158f`, menus-fix (#209) `ebf96a3c`, chan-fix (#210) `ca6b679f`,
screens-fix (#211) `212f658c`, steps-30 (#214) `ca196351`, fix-cw-meter (#222) `9ff86064`, cat-idle (#219) `990360ee`,
cat-unkey (#216) `fe9309d7`, meter-reads (#163) `84ad85f8`.

Left out: none.

## Conflicts (steps-30 only, three files, both sides kept)
- `firmware/uikeys/uikeys.c`, the Power panel: menus-fix's ten rows (protections and tuner), with steps-30's Power step bound 30 and Tune power default 30.
- `pmr171_uikeys_glue.c`, `panel_row`: menus-fix's `< value >` edit mark, drawn with steps-30's red flag (`step_red`).
  Not a text conflict but the same merge: steps-30 gave `pop_row` a ninth argument (`red`), and menus-fix's new key list
  row (`UK_P_KEYDIR`) called it with eight; it now passes 0. This glue is firmware only, so only the firmware build checks it.
- `firmware/test/test_uikeys.c`: menus-fix's ten rows and held MENU, with steps-30's 30.

## Store ids
No branch adds a store id: `ui_configuration.h` is unchanged against master (`EEPROM_FIRST_UNUSED` stays 995),
and the settings table gains no id. Nothing to renumber.

## Tests (host binaries, on `84ad85f8`)
32 binaries built and run, all exit 0, 0 failed: test_settings 6433628 checks, test_uiapps 67817, test_uikeys and
test_uikeys_rxonly 12156 each, test_uimodes and _rxonly 511 each, test_swrsweep 221, test_acall_glue 163,
test_txrefuse_glue 47, test_keyscreen 33; test_cat, test_catfreq_glue, test_catptt_glue, test_chanui, test_keys,
test_mainview, test_memmap, test_menuwalk, test_meters, test_oproto, test_pttpin, test_pwrtab, test_rtsrule,
test_setstate_glue, test_tune_glue, test_txcarrier, test_txc_glue, test_txprotect, test_vupower, test_eepromcal,
test_modeset_glue, test_modekey_glue pass (they print no count). `tools/settings-rows-check.py`: 0 failing.
Not run: the full host suite, panelsim and the firmware build (the brief).

## Next
The coordinator builds the image from `sitting-22dec` (`tools/build-uhsdr.sh`); the glue change above is checked only there.
