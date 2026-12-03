# set-hang: the SET help's hang, two stock apps gone, panel-speed's checks

Job `docs/briefs/set-hang.md`, 3 Dec 2026, on panel-speed (main 32b5f1c6, fork a8b5f839). Main set-hang 6e661087, fork set-hang ad5b497a. No device calls.

- **Hang** (fork 5fe71d38, main 63f2804d): `set_help_draw`'s two wrap loops replaced by `um_wrap` (firmware `uimodes.c`, already host-tested), which moves on at least one character a row and cuts a word wider than the line hard; rows copied with `%.*s`. Brief said fix the loops in place: one tested routine instead of a third copy. Other loops of that shape in the fork's `drivers/pmr171/` and `firmware/`: none (JS8 and FreeDV panes use `um_wrap`).
- Tests: `test_uimodes` gains "a break that falls on a space moves on" and "a word wider than the pane is cut hard" (135 checks, 0 failed; the space case is the hang's shape, not run against the old loop, which lived in the glue). panelsim `set` checks every row's help for stored -1 to 40 fits 4 lines of 308 px (exits 2 if not), then walks the knob over every row and back; `check.py` fails a scene past 120 s instead of hanging.
- **Apps** (main 1fef94f3, fork ad5b497a, roadmap 9fc198de): Q-CHAT and MESSAGE out of `ua_apps`, `UA_APPS` 15 -> 13 (page 1 holds 12, page 2 KEYS). Keyed to position: `test_uiapps` tables and the page-2 digit test (now digit 2, plus a list-length check; 25550 checks, 0 failed); panelsim's knob counts SET 9->7, KEYS 14->12, LINKS 11->9, VSWR number key 8->6; the glue's "page n of 2" now computed. No app position is stored or sent (the store keeps only APPS_ORDER 0/1; the protocol carries none), so nothing on the wire or in the store moved. No web app list mirrors it. `docs/coverage.md` doesn't list the app screen.
- **panelsim** (main 6e661087): the covered-text check now treats full-width windows sent outside a print (a band's one window) as a redraw once bands have covered every row of the print's box; a band that cuts a print no later band completes still fails at the scene's end, and any other window keeps the old rule. Result: 41/41 scenes pass, 0 warnings.
- **Not done**: end frames against the base (`linked` 1186 px, `startup`/`startfail` 316 px from panel-speed): no base run in the budget, cause not found. `apps` and `set` end frames will differ from the base by design (two tiles gone; the knob walk).
- **Checks**: `make -s -C firmware check` exit 0 on 6e661087/ad5b497a. Builds via `tools/build-uhsdr.sh`:
  - firmware-pmr171 rc=0 156s warnings=37 errors=0
  - layout: bank 1 827708 B used, 89796 B free; sectors 8-9 217704 B
  - layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff
  - firmware-pmr171-rx rc=0 156s warnings=37 errors=0
  - layout: bank 1 775596 B used, 141908 B free; sectors 8-9 195848 B
  - layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff
- **Out of date**: `docs/screen-mockup.html`, `docs/screen-plan.md` and `docs/stock-firmware.md` still list the stock's app screen (the last is the stock's, correct as is).

## Next
1. Run `tools/panelsim/check.py` on the base (4f130707 / panel-speed's base) and diff end frames scene by scene; explain `linked`, `startup`, `startfail` (tick guess unproven).
2. Owner: on the radio, open SET and turn through every row; open the apps grid (13 apps, two pages).
