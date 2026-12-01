# Report: ui-apps
Brief `docs/briefs/ui-apps.md`. Main `ui-apps` dbfed0d (code), fork `ui-apps` 48fcf76e. Nothing built or flashed; no device calls.

## Done
- Item 1, apps grid (`firmware/uiapps`, glue `drivers/pmr171/pmr171_uiapps_glue.c`): hold MENU opens it; arrows move, 1-9 and MENU open, hold MENU goes home; key 0 opens UHSDR's own menu (not in the mockup: every setting not on SET yet).

| App | Behind it | App | Behind it |
|---|---|---|---|
| DMR, A-CALL, GPS, Q-CHAT | not built page | VSWR | VSWR screen, no sweep |
| HFSS, MESSAGE, MUSIC | not built page | SET | SET screen |
| APRS, ABOUT, FT8, TEXT | not built page | LINKS | Links screen |

- Item 2, SET: 11 rows on held settings (backlight 497, auto-sleep 177, beep, step, TX lock `tx_disable`, TX range and region through `Pmr171TxPolicy_Set*`) and four new ids: 549 key labels, 550 linked view, 551 apps order (stored only), 552 clock source; `EEPROM_FIRST_UNUSED` 553, `_Static_assert`s tie the ids to the names. TX lock and TX range only set values. Host test `test_uiapps`: each row reads, sets and clamps within its range.
- Item 3, Links: on `Pmr171Oproto_LinkState` (session, control, asking per port). ▶ accepts, ◀ refuses or takes back: the link code's own keys and press check, not the mockup's MENU and '.'.
- Item 4, linked view: shown while a port holds control, setting "when linked" and the main screen free; any key takes the screen back until control ends.
- Item 5, VSWR: grid, band, marker and keys; MENU shows "The sweep transmits: off in this receive-only image"; `ua_press` marks it `tx` and the glue calls nothing.
- Item 7: plan "the apps grid and its screens" in `docs/device-runs.md`.

## Finding
- Since ui-keys the main screen's key mask is 0, so `Pmr171Oproto_Key` never saw ◀ or ▶: a link's accept prompt couldn't be answered on the radio. Fixed with `Pmr171Oproto_PanelKey`, called from our key glue; it passes the press as 2000 ms old, so the link code's hold check always passes on a short press released (high confidence from the code; untested on the radio).

## Defaults chosen
- Auto-sleep 0-15 × 10 s (UHSDR's range), not the mockup's 1/5/15 min; beep 0-20; region 6 choices.
- No pairing code; LAN shows "not built". Linked view: frequency only, no S or AF bars, no mode. VSWR draws no curve. App codes in 11B, not 17 px.
- The link code's prompt text still draws over the spectrum area and may overlap the Links screen; UHSDR's own draws over our screens are unchecked (device plan step 5).

## Not done
- Item 6, pictures: out of calls.

## Tests
Not finished on the final commits: `make -s -C firmware check test` ran past 280 s (cut off), and its second run with the panelsim check after it was still going at hand-back: pid 3226937, log `~/.claude/jobs/8d7d82b5/tmp/checks2.log`. `test_uiapps` alone: 848 checks, 0 failed, on the code of dbfed0d. The five changed fork files pass `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` with the OVI40H7 PMR171_CAT flags at 48fcf76e. Nothing built (the coordinator's build held the machine).

## Fixes (ui-apps-fix)
- The link prompt's panel key (`Pmr171Oproto_PanelKey`) takes only the panel's own RIGHT or LEFT, as `Pmr171Oproto_Key` does, for the mic's prompt too; the guard now uses when the press began (`Pmr171Keys_Began` in the key glue: when the press went stable, less the debounce) instead of a fixed 2000 ms. Fork a98b20c4.
- `test_opctl`: a prompt redraw keeps its start, a press begun before the prompt refused, one 0.5 s after accepted (612386a; `opctl: ok`). A link's key: `keys_from_panel` cases in `test_keys.c` 369-387; the glue itself has no host test. Before the fix nothing failed on the host: the 2000 ms was glue-only.
- Finding, not fixed (txpolicy left alone): a stored TX range or region out of its list is reset at load to Filters or None (`ui_configuration.c` 496, entries 342, 380), but Regional with region None refuses every TX (`txpolicy.c` 115-117), not Filters: reached by the old region lock "on" (`pmr171_txpolicy_glue.c` 36) with no region, or a bad stored region under Regional. The coordinator decides.
- `tx_disable` readers: the TX paths refuse (`radio_management.c` 565, 1134, 1646; `cat_driver.c` 48, 1269, 1297; CAT, BT, APRS, FT8 and oproto glue); besides that it greys the TUNE label (`ui_driver.c` 1202), recolours the power readout (4711) and skips the no-power and oscillator warnings (2898, 6278). Display only, UHSDR's own. `RadioManagement_TxPermitted` (`radio_management.c` 2195) returns true when TX is disabled: looks inverted, upstream's, not changed.
- `opctl_shown` sets the start once per prompt (`opctl.c` 209-215, ASKED to SHOWN only), as `bt_mic_shown` does (`btmod.c` 160-166); the panel's 250 ms redraw can't move it.
- Checks at a98b20c4: `pmr171_keys_glue.c`, `pmr171_oproto_glue.c` pass `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` (OVI40H7, PMR171_CAT, PMR171_BOARD), 0 warnings. Nothing built.

## Next
- Item 2's TX lock and TX range rows get an Opus xhigh read before image H is flashed.
- Pictures (item 6); then the device plan above.
