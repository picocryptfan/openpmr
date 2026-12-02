# settings-ids report

Brief: `docs/briefs/settings-ids.md`. Branch `settings-ids` in both repositories.

Settings the web app reaches: 30 of 40 before, 36 after. Left with no item id: CW break-in, FreeDV squelch on or off (item 4, in Next), FreeDV text sent and clip (nothing behind them).

1. Key labels, linked view, apps shown, clock (fork `576b8627`, main `e321bd8`): `CONFIG_PMR171_KEY_LABELS`, `_LINKED_VIEW`, `_APPS_SHOWN`, `_CLOCK` appended after `_SCREEN_LAYOUT` (menu numbers before them unchanged), rows "Key Labels", "Linked View", "Apps Shown", "Clock Source" in the Configuration group after "Screen Layout". One `UiMenu_UpdateItem` case reads and sets each through the SET page's own `row_get` and `row_set` (new `Pmr171UiApps_RowGet` and `_RowSet` in the uiapps glue), with the SET row's range (`ua_rows[row].lo`, `.hi`) and text (`ua_row_text`), so a change from either side shows on the other and the clock's GPS follow-on stays. The id-to-row map is `ua_menu_rows` in `firmware/uiapps` (a `_Static_assert` ties its length to the enum). Host test: `test_uiapps` `test_menu_rows` (each row the SET row by label, range a byte, each value's text the choice's, under 32 bytes, distinct, default in range).
2. Tuning step (same commits): `CONFIG_PMR171_TUNE_STEP`, "Tuning Step", the SET row's 0-6 index into `uk_steps`, set through `Pmr171UiKeys_SetStep`. Host test: `test_menu_rows` checks the row is `uk_steps` (count, each index, default 100 Hz).
3. FM squelch (same commits): UHSDR's menu has no item for `ts.fm_sql_threshold` (the value RXP_SQL sets, `pmr171_cat_glue.c`), so a new `CONFIG_PMR171_FM_SQL`, "FM Squelch", 0-`FM_SQUELCH_MAX`, 12 on reset as rxpanel's default; `_Static_assert(FM_SQUELCH_MAX == 20)` ties it to RXP_SQL's range, which `test_rxpanel` holds at 0-20. Not stored in the config, as before.
4. CW break-in, FreeDV squelch on or off: not started (budget). Next.
5. Web app (main `e321bd8`): `web/settings.js` maps the six rows to their menu labels; `NO_ID` dropped (no row uses it). `web/test/pages.test.js`: the stub menu gains the six labels; the old check that these rows had no id became a check that each lands on its own id and is not TX, and that Break-in and FreeDV Squelch still have none. `docs/settings-map.md` (`901dabd`): six rows and the counts.

Defaults chosen: reset value lo for SET's rows, 100 Hz (index 2) for the step (row_get's own fallback), 12 for FM squelch. No dependencies added, no permission changes, no TX lock or TX range default touched.

Checks: (filled from finished logs)

Next: item 4: a stored value behind CW break-in (cwpanel's Break-in row is UK_SRC_NONE) and FreeDV squelch on or off (`freedv_conf` through `freedv_uhsdr.c`), then a menu row each as item 1; then on a radio, check each new menu row against the SET page and the web app.
