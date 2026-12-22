# Report: app-settings-rows (16 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/app-settings-rows.md` (A-9, A-10 of `app-gaps`). Branch `app-settings-rows`.

## Done: A-10, the demo's table from settings.c
- `067cc426`: `tools/settings-table.js` reads `firmware/settings/settings.c` and `settings.h` and writes
  `web/settings-table.js`: 13 groups and 270 rows, the PMR-171's (model mask bit 0), with ids, kinds and flags as
  `firmware/menuwalk/menuwalk.c` gives them (`mw_row_id`, `mw_row_kind`, `mw_row_flags`, `mw_all_next`). It stops with
  an error on anything it can't read (an unknown macro, a preprocessor line inside the table, a missing choice list).
- `web/demo.js` builds the table part of its menu from that file; the UHSDR tree under "UHSDR menu" is kept as it was.
  Demo values for 12 rows (Brightness 5, Mode FT8, FT8 station, A-CALL slot 1 text, slots 1-4 on and others), every
  other row 0 inside its range. A list's text is its choice from lo (two lists have lo above 0); a number shows its zero
  text at 0, else value times mul plus unit. Info rows show "demo". `web/index.html` loads `settings-table.js` before `demo.js`.
- `b5a61136`: a test fix (below).
- Brief and code differ: the web tests have no build step (`tools/merge-check.sh` runs `node --test web/test/` as is),
  and the page loads static files. So the generated file is committed, and the new test
  `web/test/settings-table.test.js` runs the generator and fails when the file is out of date
  (`node tools/settings-table.js` writes it again). It also checks the demo has every group and row of the table with
  the radio's ids, kinds, flags, labels and ranges.

## Tests changed with the demo (strength kept, expected values now the radio's)
The tests below checked the old hand-made demo table; each failed after the change and passes with the radio's values:
- `pages.test.js`: 13 groups, not 8; Broadcast FM is page 12 and its rows are the table's; the Transmit group's first
  four rows (TX lock, TX range, Region, SWR trip) as before, from 68 TX rows now; choices "filters, regional, wide
  open" and "IARU region 1..3, United States"; Tuning step's 8 choices (50 Hz was missing); Region's help; TX range
  reads "filters"; the version 1 backup now finds Clock source (R(552)) instead of naming it missing; `search('swr')`
  holds R(426) and only table rows that say SWR.
- `settings.test.js`: the item count is UHSDR's 47 plus the table's groups and rows; `search('tx gain')` holds item 20
  and only rows saying both words.
For review: whether these keep what each test meant.

## TX rows
`web/settings-ui.js` is not changed, so every guard the app has today stays: control needed, the TX mark, the restore's
TX checkbox. The demo's TX rows carry the TX flag from `settings.c` (68 rows) and are refused while keyed, as before.

## Tests on b5a61136
`node --test web/test/`: 304 pass, 0 fail. `node tools/page-load.js`: pass. `node tools/layout-check.js`: pass in 152
cases, 4 known failures (front panel keys on a phone, review job 5). No firmware build, no radio. No screenshot made.
## Round 2: A-9, one control per row (brief `app-settings-rows-2.md`)
- `6f392a30`: `web/settings.js` gains `controlOf(row)` and `change(session, item, raw, how)`, and `wheelGuard`.
  A table list row with its choices gets a select (option value min + index); a number row gets the − and + steps
  and a field to type in (`type=number`, min and max from the radio); on/off rows and UHSDR lists without choices keep
  − and +; Run and text rows as before; info rows (kind 4) no control. A select or typed value sends SET_VALUE on
  change; the row then shows the radio's answer, even in the field with focus (a table row clamps, so 99 shows as
  10). A refusal reads the row again and puts its value back, with the radio's reason in `#set-why`. A value that is
  not a whole number (empty, 4.5, text) is not sent and goes back. A wheel over the number field with focus is
  stopped (`preventDefault`); without focus the page scrolls as usual.
- TX rows: the select and the typed value wait for the row's Set button (on change the app says to press Set); the
  − and + steps send at once, as before. Default I chose: the TX select waits too, since a closed select's arrow
  keys change it at each press. Non-TX number rows lost their Set button (Enter or leaving the field sends).
- Phone (max-width 30rem): each row's control goes on its own line under the name and value (`web/index.html`).
  That changes the table to block and flex there, so screen readers may lose the table's row reading; each control's
  label names its row ("Choice for TX range", "Value for ...").
- `tools/layout-check.js` now reads the demo radio's settings before its views, so the Settings rows are in the
  390 px check. First run with the new controls: 4 new failures, 390x844 settings/radio "view wider inside (405 >
  366)". Fixed by the phone rule above. Not known whether the old rows were too wide too (not run before the change).
- New tests, `web/test/settings-rows.test.js` (5): each kind gets its control (every demo row); a select and a typed
  value set on change and show the radio's answer (clamp included); a refused (101) or unreadable value goes back; a
  TX select and number row send nothing on change, get ERROR 7 and their value back while keyed, set by Set; the
  wheel guard. They call functions 74094ce9 lacks, so they cannot pass there (not run there).
Round 2 tests, on `6f392a30`: `node --test web/test/` 309 pass, 0 fail; `node tools/page-load.js` pass. `node tools/layout-check.js`:
pass in 152 cases, 4 known failures (front panel keys on a phone, review job 5), run on the worktree just before that
commit with no change after. No firmware build, no radio, no hand test with a keyboard or screen reader.
## Round 3: a typed number is the value as shown (brief `app-settings-rows-3.md`)
- `7fe4604c` merges `origin/master`, no conflicts. No row stores tenths of a watt (the brief's example); 7 rows have a
  multiplier, Screen sleep to FM station. `893ebc8a`: `shownValue` in settings.js, both ways, rounded to the row's
  step; a number control's range and step as shown; out of range refused in the app with its range, nothing sent.
  The link carries no multiplier, so it comes from `web/settings-table.js` by row id (a radio whose table differs
  would convert wrong). Tests changed: row 11's 101 and a table row past its top now expect a refusal in the app; new
  cases for Screen sleep, FM station and TX to RX delay (a TX row). Not done: Brightness and LED brightness
  (ST_F_REV) show hi minus the value; the table lacks the flag, so their field takes the stored value (next review).
- On `893ebc8a`: `node --test web/test/` 311 pass, 0 fail; page-load pass; layout pass in 152 cases, 4 known failures.
## Round 4: Aram's review of 16 Dec (brief `fix-77-1.md`)
- `1862a427` merges master (79 commits, no conflicts); `5a0d9536` remakes the table. `7e2c6d34`: a TX row's - and +
  move its field and send nothing (Set sends), or ask first with no field (TX lock); a stored value stays in range (NR
  200 stays 200); a typed value off the steps (Time zone 100) is sent only after a confirm shows the nearest (105 min).
  `838949b8`: drift check reads CRLF as LF. Not done: a multiplier version check. On `838949b8`: web 314 pass, 0 fail.
- Carry (22 Dec, brief `carry-g.md`): merges base 3155ab50 (clean), #78's approved head 117d8eab (settings.js: #78's
  reversed rows with #77's range clamp; the table made again) and #66's 145b00eb (clean; table made again). Web
  481 pass, 1 fail: round 4's Brightness step picks its direction from the stored value, wrong for a reversed row.
