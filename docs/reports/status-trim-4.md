# status-trim-4 report

Branch `status-trim-4` (pushed). STATUS.md 4,496 -> 3,645 words; still 1,145 over the 2,500 limit.

Words by section (before -> after): Decisions in force 1,890 -> 1,104; Queue 459 -> 394; Waiting on me 1,086 and Session handoff 450, Pick up here 301, Parked 100 unchanged (not touched, by the brief); Usage 159, Routines 15.

Moved word for word to `docs/status-archive.md`: 17 Decisions lines under "Moved 3 Dec 2026 00:0x UTC (status-trim-4, Decisions in force: recorded elsewhere)", 1 Queue line under its own heading. Every moved line's first 60 characters found in the archive (0 missing, checked by the move script). Commits: Decisions 1st, Queue 2nd (see `git log`).

| Line (first words) | Recorded in |
|---|---|
| 2 Dec 22:03 tuning line dimmer | `docs/screen-mockup.html` 383, `firmware/mainview/mainview.h` 24, `docs/reports/tune-line.md` |
| 2 Dec 21:31 quick press mode | `docs/reports/mode-menu.md` items 1-2 |
| 2 Dec 05:46 top panel a third | `docs/reports/layouts-3.md` (items 1-3, lines 6-18), `mainview.c` 19 |
| 30 Nov 04:53 the encoder | `docs/reports/encoder-2.md` |
| 30 Nov 01:58 three tx settings | `CLAUDE.md` (TX range bullet), `docs/reports/tx-bound-2.md` 20 |
| 30 Nov 02:20 wide open 1-520 | `docs/roadmap.md` 66 (item 30) |
| 28 Nov flashable on tbr-119 | `CLAUDE.md` (Other models), `docs/hardware-reference.md` 306, 503 |
| 27 Nov we will emulate | `CLAUDE.md`, `docs/roadmap.md` 8 |
| 27 Nov both repositories private | `CLAUDE.md`, `docs/working.md` 7 |
| 27 Nov opensource firmware working | `docs/roadmap.md` 59-60 (items 23, 24) |
| 27 Nov the feature list | `docs/roadmap.md` 8, `CLAUDE.md` |
| 27 Nov add these features | `docs/roadmap.md` (the list itself) |
| 29 Nov ok you are project number 1 | `CLAUDE.md` (Agents bullet, Rank 1) |
| 29 Nov when its setup (24/7) | `CLAUDE.md` (Device bullet) |
| 29 Nov i dont have a dummy load | `docs/roadmap.md` 66 (item 30), `CLAUDE.md` (key-up needs the owner) |
| 30 Nov 15:28 audio settings | `docs/roadmap.md` 47 (item 14) |
| 29 Nov 23:07 T9 on keypads | `docs/roadmap.md` 111 (59), 142 (84) |
| Queue: TX range Regional, region None | `firmware/txpolicy/txpolicy.c` 144, fork 90b0feed, `docs/reports/ui-apps.md` |

Kept though close: 30 Nov 04:27 more agents (the `/usage` reading, T9 space; `t9-text-2` records only the space and word list); libraries as submodules (`docs/working.md` 11 has the rule, not the ft8_lib and vp-digi facts); the 2 Dec 06:15, 03:34 and 04:05 key and layout lines ("No button says its second use", "dial lock held off", "no image W" are in no doc); 27 Nov handoff and lock lines (the untraced second interlock, region lock as a setting are not in `CLAUDE.md`); the fork-repository line (the Makefile pointer is in no doc); 23:06, 23:26, 22:58 lines (parts recorded only in the line); 23:45 EEPROM line (`eeprom-import.md` doesn't say the other settings aren't imported); 330-480 widening (code has it, the 54-70 part not found); "non stop one agent at a time" (superseded, not recorded).

Left over the limit, by section: Waiting on me 1,086 (not touched; items answered or defaulted already moved by the coordinator, the rest are open), Decisions 1,104, Queue 394, Session handoff 450 + Pick up here 301 + Parked 100.
What would fix it: (1) the coordinator trims Waiting on me and Pick up here (about 600 words); (2) a docs job writes the unrecorded Decisions lines above into `CLAUDE.md`/`docs/working.md`/the keys and layout docs (key rules to `docs/keys-plan.md`, the UI answers to the mockup notes), then moves them: about 700 words; (3) or the owner raises the file's limit to 3,000-3,500 words.
Stale doc found, not changed: `docs/roadmap.md` 13 still says the TX bound "is never a setting" (replaced 30 Nov by the three TX range choices).
