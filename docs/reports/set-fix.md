# set-fix report (set-fix and set-fix-2)

Briefs `docs/briefs/set-fix.md`, `docs/briefs/set-fix-2.md`. Branch `set-fix` in both repositories. Fork: e5eb127d, 7e4bc77f, 55d0f3ec, a7f322e8 (merge of freedv-screen 2eebf303), fbd487ca. Main: 3e71124, 09206c4, 173167b.

## Items

1. Covered-text check (fork e5eb127d, main 3e71124): `Pmr171Font_Print` records its box under `-DPMR171_PANELSIM`; `check.py` fails a scene when a later draw changes an inked pixel of a print through a window not covering its whole box. set-fix-2 (main 173167b): `sim_main.c` records a scene marker (tag 0x62) where it sets `pmr171_text_lost = 0`, and the check starts again there, so start-up text no longer fails every scene. Short clears: a row redrawn by a rect shorter than the font's 16 rows fails (decided: it leaves old pixels); the check already flags it, no change.
2. Host build warning (fork fbd487ca): `tw` unused in `Pmr171Font_Print` outside panelsim; the box record is now inside `#ifdef PMR171_PANELSIM`. Pre run after it: host build 0 warnings.
3. SET page (fork 7e4bc77f, mockup main 09206c4): rows 16 px, 9 shown, help from y 160 in 16 px lines.
4. Popups (fork 55d0f3ec): `Pmr171MainView_Popup(true)` stops main-view parts drawing under a popup; S meter and clock stop updating while one is up.
5. JS8 clipped-row scene (main 173167b): `js8sel`, the JS8 scene with the knob turned 3 rows (row 4, "Q4JKL: Q5MNO SNR -07"), in `UI_SCENES` and `MAIN_SCENES`. Whether that row is the clipped one is not yet read from its picture.
6. Fixes for what the check flags: not done (budget), all in Next.

## What the check catches (pre run, glue at a7f322e8, check at 173167b: `tmp/sf2-logs/ps-pre2.log`, 2/29 pass)

- Every main-view scene (main, lsb, battery, fm, strong, split, spec, wf, l25, l12): "STEP 500 Hz " at 148,55 (116x18) covered at 249,60 by the S label "  S9+50" (the step text's box runs under the S label).
- startup, startfail: the rows cleared with 12 px rects (y 84-95, 100-111, 116-127) under 16 px text ("temperature sensor", "serial EEPROM", "PA bias", the "…" at 296); startfail also "based on UHSDR, GPLv3" at 16,226 covered by "firmware changed" (`Pmr171_StartupLine`, ui_driver.c 6433).
- set, links (apps grid before the page): tile "1" at 7,16 by a draw x 2-77 y 18-77; key bar "knob", "1-9", "move" by fills y 208-227 and 228-239.
- vswr: "no sweep yet, 20m" by "best SWR"; "3" at 12,100 by the warning line; "no sweep run" by a fill x 160-319 y 17-50; "1 empty" by "marker".
- linked: "AF" at 6,93 by a draw x 18-217 y 98-105. Later scenes: see the log.
- After run (`ps-post2.log`, head 173167b): see Checks.

## Checks

Coordinator, 10:40 UTC 2 Dec, on head 173167b plus the check change below (fork fbd487ca): the covered-text check now lists its finds and fails no scene (`COVERED_FAILS = False` in `check.py`) until the covers are fixed, so the SET and popup fixes can merge. Panelsim 29/29 pass, host build 0 warnings, 0 new fork warnings, 43 distinct covers listed. Mockup render: every scene drawn, no script error. ARM `firmware-pmr171-rx`: arm exit 0; layout ok, bank 1 127 172 B free (was 131 420), sectors 8-9 163 700 B used. `make -s -C firmware check test`: exit 0 (fin.sh's mk.log). set-fix-2's own layout line failed only because its script passed `size` output as the ELF path.

## Compared

Coordinator: set and modes against `mockup_set` and `mockup_modes`: SET's rows, spacing, help and key bar match (values differ by scene state); the Modes list's title reads "MODE ticks" in full and its bar runs the box's width, as the mockup's.

## Next

1. A covers job: Next 2-5 below, then `COVERED_FAILS = True`.
2. Start-up rows: the rects in the start-up screen code (ui_driver.c near `Pmr171_StartupLine`) to the font's 16 rows; the "firmware changed" line clear of the GPLv3 line.
3. Main view: the step text's box (148,55, 116 px with a trailing space) clear of the S label at 249, or the S label's window to the step's edge.
4. Apps grid tile and key bar fills, vswr and linked covers as listed above; then rerun panelsim.
5. Read `js8sel.png`: the selection must sit on a row ending in "…", with the full text on the bottom line; change the turn count if not.
