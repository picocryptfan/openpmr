# sb-poweroff: a mode's sideband pick survives a power-off

Brief `~/.local/state/openpmr/briefs/sb-poweroff.md`, branch `sb-poweroff` from master 3760ca18. No radio, no SWD; the firmware build is the coordinator's.

## Overlap
PR #97 (`cw-r-cat`) and #98 (`chan-recall-mode`) don't fix this: neither touches `pmr171_modekey_glue.c`, `firmware/uikeys` or the settings store.

## Cause
`uhsdr/mchf-eclipse/drivers/pmr171/pmr171_modekey_glue.c:26` (at 3760ca18): `static uint8_t sb_mem[UK_MODES]`, each mode's last sideband (0 none, 1 USB, 2 LSB), was RAM only. RTTY and PSK take their side from it (`sb_start`, `Pmr171ModeKey_DigiStart`), FT8, FT4, JS8, WSPR, Olivia, NavTex, DSC, Feld Hell, SSTV and WeFax too (`Pmr171ModeKey_Set`). `ts.digi_lsb`, where RTTY's and PSK's side lives, isn't in the settings table either (`ui_configuration.c`), so after a restart every mode started on USB, and a start in RTTY or PSK came back on USB whatever was picked.

## Done
1. Test, a5744ac4: `firmware/test/test_modekey_glue.c` picks RTTY LSB, PSK USB and FT8 LSB through `Pmr171ModeKey_Now`, copies the saved ids, clears RAM (the restart), loads, and checks RTTY back on LSB, PSK on USB, FT8's LSB pick, none for SSTV, JS8 and CW; an empty store gives USB; a store of all 3s reads as none; an all-LSB store leaves CW and AM with none; CW's start keeps its one side. `firmware/Makefile` cuts `Pmr171ModeKey_DigiStart` and `Pmr171ModeKey_SbLoad` out for it; `test_modeset_glue.c` gains `pmr171_sb_keep`. Before the fix (a5744ac4) the test doesn't build: `UK_SB_KEEP_IDS` undeclared.
2. Fix, f567c7b8:
   - `firmware/uikeys`: `uk_sb_keep` packs `sb_mem` in 3 u16 ids, 2 bits a mode, 8 modes an id; `uk_sb_restore` unpacks, with a pair of 3 and any mode with no sideband (CW, AM, FM, APRS, DIGI) as none.
   - `pmr171_modekey_glue.c`: `pmr171_sb_keep[3]` is repacked at each pick noted (`Pmr171ModeKey_Now`, the LSB/USB flip in `Pmr171ModeKey_Set`). New `Pmr171ModeKey_SbLoad`: restores `sb_mem` and, in DIGI, sets `ts.digi_lsb` to RTTY's or PSK's pick (`DigiStart`).
   - `ui_configuration.c`: the 3 ids in the settings table; `Pmr171ModeKey_SbLoad()` at the end of `UiConfiguration_LoadEepromValues`; `Pmr171ModeKey_Now()` at the start of the save (RX branch), so a side picked through UHSDR's menu since the MODE key last looked is noted before the save. Both under `PMR171_BOARD`.
   - `ui_configuration.h`: `EEPROM_PMR171_SB_KEEP` 992-994, `EEPROM_FIRST_UNUSED` 964 to 995.
3. Docs, 607e07ff: README's known bug line now says plain DIGI keeps no pick of its own; a CHANGELOG line under "Not released yet", Digital modes (a new section there), not tried on the radio.

## Defaults chosen
- Store ids 992-994: open PRs claim 964-991 (#175 964, #198 988, #183 990, #190 991, whose comment says "964-990 claimed by open branches"). Ids 964-991 stay unused on master until those merge. Whether the larger `MAX_VAR_ADDR` (994) still fits the store page's free-slot check (`ui_driver.c:3045`) was not checked on the radio; #190 already goes to 991.
- An old store (no ids 992-994) loads 0: every mode USB, as before.
- Plain DIGI (no codec) and FreeDV are `UK_SB_NONE` in `uk_sb_kind` and keep no pick in RAM either; left as they are. Giving DIGI a pick of its own changes the MODE key's LSB/USB flip there (`uk_sb_flip`), so it is a separate job.

## Tests, on f567c7b8 (host, built from clean, single binaries)
test_modekey_glue, test_modeset_glue, test_uikeys, test_uikeys_rxonly, test_uiapps, test_menuwalk, test_settings, test_uimodes, test_uimodes_rxonly: 9 of 9 pass, no warnings. No full suite, no firmware build, no radio.

## Device steps (for the coordinator, receive only)
1. Build and flash; pick RTTY, set LSB; pick FT8, set LSB; power off and on in RTTY: RTTY on LSB (RT-L).
2. Pick FT8: LSB. Pick PSK: USB.

## Dependencies, permissions
None added; no permission changes.

## Next
Done; draft pull request open. The coordinator builds the firmware and runs the device steps.
