# acall: the A-CALL app (report, running record)

Brief `docs/briefs/acall.md`. Base: main 17209222, fork 09f524e1.

## Built
- `firmware/acall/acall.{h,c}`: the run (slot, n of COUNT, DELAY in receive between sends, each end, fields filled at each send, an empty {CALL} or {GRID} refused, the TX check's refusal ending the run with its reason), the screen's slot and state lines.

## The stock's values (docs/reports/settings-trace-2.md §2, from the image, medium unless marked)
- Four slots with an enable each ("INPUT" shown when empty, high); CW, or RTTY/BPSK in DIGI.
- COUNT: stored 1, 0-99 (id 492, high); the dialog's box 1-1000 does not survive a restart. Ours: 1-99, default 1.
- DELAY: stored 3 s, 1-60 (id 493, high); the dialog shows 5 and takes 1-100. Ours: 1-60 s, default 3 (the stored one).

## Tests
- `firmware/test/test_acall.c`, 7 groups, all passed. Each shown failing with code taken out of a copy of acall.c: busy hold removed 6 fails; the DELAY check 2; the COUNT end 2; acl_stop 129; the {CALL} check 1; the {GRID} check 3; the refusal's end 6; the fill at a repeat 2.

## Next
- Tile and screen (uiapps, fork glue), settings rows from id 675, panelsim scene, checks.
