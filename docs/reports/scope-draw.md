# scope-draw: the screen draws the scope and waterfall from our model (purge D7, step 2)

Branch `scope-draw` in both repositories. Running record; Next at the end.

- Model (main 99c52a0c): `scope_column` (one column's kinds, rows y0 to y1), `scope_changed_rows` (the rows two frames differ in), `scope_render` built on them; `scope_set_log10` (the columns' log10, log10f until set). `test_scope` 66 checks, 0 failed.
- Fork (05fd1960): `drivers/pmr171/pmr171_scope_glue.c`; ui_spectrum.c calls it under `PMR171_BOARD`.
- Panelsim: new `zoom` scene (span 2). Against today's (fork 252f2c12) on 6 scenes: pixel-identical after the fast log; with log10f, 10 waterfall pixels one palette step off in 4 scenes.
- Next: the final chain (build, ELF, full panelsim, make check test), then the report's last form.
