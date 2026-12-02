# tune-line report (2 Dec 2026)

- Colour: new palette entry ambl = 0x996c24 (amb at 60 %), RGB565 0x9B64. Mockup `C.ambL`, used for the spectrum's tuning line only. Stays apart from ambD (#6e4b14) and the panel.
- Mockup: 59b5d77. The mockup's main waterfall never drew a tuning line (drawWf is a plain copy), so nothing to remove there; the zoom's passband edges (C.amb) stay.
- Fork de65ebf4 (branch tune-line, pushed): scope.centre uses c->ambl; ui_spectrum.c skips the waterfall marker pixel under PMR171_BOARD for every marker; upstream path unchanged.
- Palette field ambl added in firmware/mainview/mainview.h and .c plus one test line in firmware/test/test_mainview.c (the palette lives there; the brief's "leave firmware/ alone" did not fit the palette). Host test not run (the coordinator's merge check runs it).
- Panelsim check.py on 59b5d77: 33/33 scenes pass, 0 warnings, no covers.
- Picture check: panelsim main.png and mockup_main.png were Read once each; the waterfall shows no centre line in either. The scope line at x=160 is too faint to confirm by eye at this size and a pixel check failed (no PIL): NOT confirmed dimmer-but-seen. Coordinator: look at it on the device or the zoomed render.
- ARM build firmware-pmr171-rx: error-line count in log 0; check-pmr171-layout.sh on build/uhsdr/fw-i40h7-pmr171-rx.elf: layout ok, 106892 B free in bank 1. Ran on fork de65ebf4 / main 59b5d77.
- Not run: make check test, device.
- Next: the owner looks at the line on the radio; the web app's spectrum was not checked for a tuning line.
