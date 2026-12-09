# scope-fix: black boxes over the scope, and the CONTROL prompt

Main `scope-fix` 3fa99555 (on 29306de1), fork `scope-fix` 11d89bf1 (on 899e46e8). No device runs.

- **Cause (high confidence, from the code and the photos; not read on the radio).** The link's operator panel (`pmr171_oproto_glue.c` `panel_draw`, rows `full.y+4` to `+42`) prints its three lines with a Black background over the scope, and erases them by printing them again in Black on Black. The scope glue's column cache (`pmr171_scope_glue.c` `Pmr171Scope_Draw`, from cdba2a36/1833ae9a) then redraws only each column's changed rows, so the black stays above the trace; the grey shapes inside are the trace's past heights. Evidence in the photos: three dark boxes 14 rows apart with gaps between, inside the scope's top rows; at both edges the box ends where the edge labels start, because a label's repaint (`UiSpectrum_Pmr171Repaint`) Forgets its columns and those redraw whole. The prompt's erase path came with the CONTROL prompt; which commit and why ACCESS 1 showed no prompt on the owner's radio are not known (see Next).
- **CONTROL prompt not seen.** While up, the scope's changed rows draw over the prompt's text between its 250 ms redraws (the code's own comment says so). Not reproduced with a real CONTROL request in panelsim: the scenes draw the prompt as `panel_draw` does.
- **Waterfall "flat tan".** Not established as a fault: on this panel near-black greys photograph light (the strip, 0x1b1a16, looks light grey in the same photo), so tan may be the palette's low entries. Settles it: a photo of a `main`-scene build at the same angle, or SWD reads of `sd.waterfall_colours` (512 B) and one line of `sd.waterfall` at `sd.wfall_line` in receive.

## Fix
- `Pmr171Scope_Overlay(y0, y1)` (`pmr171_scope_glue.c`, near `setup`): the columns skip the rows an overlay holds; when it ends, its rows get the background and grid back and its columns are Forgotten, so they redraw whole. `panel_poll` sets it before each prompt draw and clears it after the erase (`pmr171_oproto_glue.c`, `OP_PANEL_ROWS` 42).
- Tests: panelsim `promptup` (the middle line's box holds no trace, fill or background colour after 2,000 ticks) and `promptgone` (no black left in the scope box after the erase). `SCF_OLD=1` runs them the old way (no overlay): see Checks for whether each failed before.

## Checks
On main 3fa99555, fork 11d89bf1: `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok, bank 1 71,964 B free (floor 65,536 met); ELF `/home/user/Work/pmr171-open-source/build/flash/scope-fix-11d89bf1.elf` (9,513,656 B, checked). `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, pins ok, bank 1 138,272 B free.
Not run (out of calls; the chain was stopped at 02:32 UTC, nothing left running): panelsim (with the fix and with `SCF_OLD=1`), `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`. So whether `promptup` and `promptgone` fail before the fix and pass after is not known yet.

## Next
- Run `/home/user/.claude/jobs/8d7d82b5/tmp/scf-chain/chain.sh DIR` (or its panelsim, node and make steps only): `promptgone` and `promptup` must fail under `SCF_OLD=1` and pass without it, with all other scenes passing. If `promptup` passes under `SCF_OLD=1` too, the scope does not overdraw the prompt in panelsim; then the CONTROL prompt part is "not reproduced" (the coordinator: it did show at 02:17:57 UTC), and that half of the fix can be argued either way.
- SWD reads, in receive, with a CONTROL request pending (ACCESS 1): `pmr171_oproto_glue.c` statics `shown_what` (1 B), `panel_ms` (4 B), `ports` (the `ctl.prompt` field); on the fault screen, `st_old` (320 B) in `pmr171_scope_glue.c`: all 0x8x says the cache believed the black columns drawn.
