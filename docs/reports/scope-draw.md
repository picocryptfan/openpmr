# scope-draw: the screen draws the scope and waterfall from our model (purge D7, step 2)

Branch `scope-draw` in both repositories. Running record; Next at the end.

- Model: `scope_column` (one column's kinds, rows y0 to y1) and `scope_changed_rows` (the rows two frames differ in), `scope_render` now built on them; `test_scope` 65 checks, 0 failed.
- Next: the fork's glue (`pmr171_scope_glue.c`) draws from them; then the panelsim scenes and the chain.
