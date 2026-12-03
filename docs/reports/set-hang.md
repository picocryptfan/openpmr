# set-hang: the SET help's hang, two stock apps gone, panel-speed's checks

Job `docs/briefs/set-hang.md`, 3 Dec 2026, on panel-speed (main 32b5f1c6, fork a8b5f839). No device calls.

- **Hang** (item 1): `set_help_draw`'s two wrap loops (fork `pmr171_uiapps_glue.c`) replaced by `um_wrap` (firmware `uimodes.c`), host-tested, which moves on at least one character a row and cuts a word wider than the line hard. Other wrap loops of the same shape in the fork's `drivers/pmr171/` and `firmware/`: none (the JS8 and FreeDV panes already use `um_wrap`).
- Tests: `test_uimodes` gains "a break that falls on a space moves on" and "a word wider than the pane is cut hard" (135 checks, 0 failed). panelsim `set` now checks every row's help (stored -1 to 40) fits 4 lines of 308 px and walks the knob over every row; `check.py` fails a scene that runs past 120 s.

## Next
- Item 2 (apps), item 3 (panelsim checks), builds, layout checks.
