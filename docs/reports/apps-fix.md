# apps-fix: MUSIC joined, the panelsim scenes, the checks (report)

Brief `docs/briefs/apps-fix.md`. Base main 0c633a4c, fork 1942d228. Branch `apps-fix` in both. Code: main 27d1c67c, fork 354fc286.

## Joins (`origin/music`: main d29c3f81, fork c3a74a79)
- Main, 5 files: `uiapps.c:106-108` both open cases kept, MUSIC's tile line added (its doubled comment cut to one); `check.py:37` and `sim_main.c:221` scene lists: "music" after "acallrun"; `sim_main.c:943` music's case after RADIO's; `stubs.c:554`, `:568` both stub blocks; `mainbuild.py:27` "musicapp" added to acall-2's list.
- Fork, 1 file: `pmr171_uiapps_glue.c:2573` acall-2's A-CALL case (closing the entry) and music's MUSIC case both kept.

## Scenes (panelsim on the merge: 108 of 116; `music` passed there)
- `acallrun`, `radiopre`: the body redraw, `banded(16, 212, ...)`, ran to row 227 and covered the key line (rows 224-239). Fix (fork 354fc286): `acall_body` and `fm_body` fill 16-223 (`pmr171_uiapps_glue.c:1580`, `:1628`), their redraws `banded(16, 208, ...)` (`:2573`, `:2603`, `:2691`, `:2702`).
- `setfm`: fmapp (08b52522) moved Broadcast FM from Sound to its own group, as its report says; the scene still turned 13 rows in Sound. Scene out of date: it now opens the Broadcast FM group (`sim_main.c:979`).
- `fuapps`, `fuappsref`, `fuappsout`: the scene took System to be the last group (`ST_GROUPS - 1`); acall (7ee8511b) and fmapp added A-CALL and Broadcast FM after it, so the scene opened Broadcast FM. Scene out of date: `sim_group("System")` finds the group by name (`sim_main.c:726`, `:743`).

## Checks
Running (chain started 23:42 UTC on main 27d1c67c, fork 354fc286).

## Next
- MUSIC, GPS, APRS and HFSS redraws have the same `banded(16, 212, ...)` over the key line (`pmr171_uiapps_glue.c:2589`, `:2609`, `:2681`, `:2688`, `:2697`, `:2707`); no scene catches them yet. Not changed here (the brief named A-CALL and RADIO).
