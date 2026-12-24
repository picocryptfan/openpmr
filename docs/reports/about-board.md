# about-board: the About screen's board line

Known issue 25 (in #320's `docs/known-issues.md`, not on master; #320 not edited): "The About screen says hardware V4.0 on any board."

- Finding: our firmware's About never printed V4.0. Its Board row showed only the model name ("PMR-171") or "unknown: receive only". "HW: V4.0" is the stock firmware's About (variant A above 1, `docs/hardware-unknowns.md` row 11). The CAT identity reply carries only the model identity byte and the link has no board line, so neither changed.
- Fix (ebd757067): new `rfp_board_label` in `firmware/rfpath/rfp_board.c` writes the matched row's name and variant A from the table keyed by model id and A, for example "PMR-171, board variant A 2". The glue passes `pmr171_board`, the same board the power tables use. An unknown board, or one not settled, gives nothing, and About says "not known: receive only". No hardware version is shown, because which marking each variant A is, is not known.
- Tests (before: the new tests on the base code; after: on ebd757067): test_board failed to build before (no `rfp_board_label`) and passes after: unknown, an A with no row, NULL, a short buffer. test_uiapps had 1 failure before (the "not known" text) and 67762 checks, 0 failed, after.
- Manual: `docs/manual/03-keys-and-screens.md` ABOUT line says what the board line shows.
- Firmware build: queued for the coordinator (`fw about-board test_board test_uiapps`); its result is not known at this writing. Panelsim (the glue) not run.
- Out of date: known issue 25's first sentence on #320. Suggested: "The About screen shows the model and board variant A, not the board's marking."

## Next
The coordinator: the queued firmware build, then panelsim's about scenes in the merge check, then fix known issue 25 on #320.
