# settings-doc: `docs/settings-app.md` §1 brought up to the settings table

Agent: pmr171-dev, Sonnet (docs). Call budget 30, hard: 8 for reading, 16 for the doc, 6 for the check and the report. Never guess (a hard rule since 8 Dec 2026): a range, default or meaning you can't read from the code is written "not known" with what would settle it.

Worktree `/home/user/Work/pmr171-wt/settings-doc`, branch `settings-doc` (main 3841afd1, fork 2f551c29). Read `docs/settings-app.md` §1 (its row format) and the table in `firmware/settings/settings.c` (by search and ranges), and `tools/settings-rows-check.py`'s output (`python3 -I tools/settings-rows-check.py`: "89 rows of §1, 248 table rows").

1. Every row in the table that §1 lacks gets a line in its group, in §1's own format: label, range and step, default, what it does in one plain sentence, TX-flagged or not. Most come from menu-out (fixes 1-9: the bit-field rows, the colour row, TX meter, frequency font, TX filter, the CW decoder bits, FLAGS1/FLAGS2/EXPFLAGS1 rows) and settings-g7-10. Take each from the table's own fields and help text, and the setter in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c` where the table doesn't say.
2. §1 names the lists the rows check keeps (HELD with its 11 calibration fields and the two band-scale bits, NOT_READ, the touch-only bits, INTERNAL) in one short paragraph each, with why.
3. If the rows check compares §1 with the table, it reports 0 missing after your change; if it doesn't, say so.

Plain words, Canadian spelling, sentence case (read `~/claude-guides/claude-style-guide/STYLE.md`'s plain-writing part first). Docs only: no code. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sd-*`. Commit and push after each group. Report `docs/reports/settings-doc.md`, at most 12 lines: rows added per group, rows marked not known, the rows check's line. Hand back at most 3 lines. Written 8 Dec 2026 by the coordinator.
