# js8-screen: JS8's own screen, in the mockup and on the radio

Brief `docs/briefs/js8-screen.md`. Branch `js8-screen` in both repositories, from `js8-rx` with `ui-fix-3` merged first (`--no-ff`, no conflicts in either: here f5fafec, fork f77d1310).

1. Mockup (dea86e1, fac9427): `vJs8` in `docs/screen-mockup.html`, a JS8 button and mode (MODES index 8, home `js8`). Strip: JS8, the submode, frequency, RX, seconds left, sort; the slot bar by the submode's period (Normal 15 s, Fast 10, Turbo 6, Slow 30). Left: the last slot's frames as text (dB, Hz, text; ours red and bold, CQ amber). Right: "Heard" (newest first, call and SNR) and "To Q9YOU" (sender amber, message under it, newest first, three at most). Line 206-228: "Receive only: no heartbeat, no replies". Key line: knob pick, ◀▶ sort, MENU hold: apps.
2. Radio (fork 3b016eab): `drivers/pmr171/pmr171_js8_ui.[ch]`, the same view in P171 Mono 11/11B and the main view's colours; added to the Makefile's JS8 line. Hooks in `pmr171_uimodes_glue.c` (one line each): the draw, the 100 ms tick, the knob and sort, the receive line, the key line's pairs, the strip's mode name, and a redraw when the setting moves between FT8/FT4 and JS8. A/B on the JS8 view says "JS8 has no even or odd slots" and leaves FT8's slot alone.
3. Screen data call (fork 3b016eab): `Pmr171Js8_Line(i, out, n)` in `pmr171_js8_glue.[ch]` renders frame i of the list as JS8Call shows it (CQ/HB call grid; "from: to CMD num"; compound call grid; data text; the raw air text when a frame won't unpack). Nothing else in that file changed.
4. Pictures (dea86e1): panelsim `js8` scene (setting 523 = 3, 14.078 MHz, six frames, five stations, two messages, stubs in `scene.c`); `mockup_js8` in `tools/mockup-shot.js`; `js8` in `compare.py`.

Checks: panelsim `check.py` on fork 3b016eab with dea86e1: 18/18 scenes pass, 0 host warnings, 0 new fork warnings. Run before the mockup-only fix fac9427, which touches no code panelsim builds. No ARM build (the coordinator's image build is the compile).

What still differs (cmp_js8, looked at): the mockup's strip shows a clock and the radio's doesn't in panelsim (no RTC there, as in the other scenes); seconds left and the slot bar differ (wall time against the sim's clock); the mockup's key line says "MENU hold: apps", the radio's "MENU hold apps" (the radio's FT8 view's form). The rest lines up.

Defaults chosen: the decode list shows each frame, not joined messages (joined text lands in the inbox); sorts are FT8's (time, SNR, CQ first); the mockup's JS8 key table reuses FT8's (its help table still lists FT8's answer, CQ and slot keys); the mockup's mode map box (line 170) still says "FT8, FT4, JS8".

Not checked: `Pmr171Js8_Line` and `js8_cmd_name` names on the radio's own frames (panelsim stubs them); the view on the device.

Next: the coordinator builds the image with fork 3b016eab; a mockup key table of JS8's own (`JSK`, receive keys only); a device look at a live JS8 band.
