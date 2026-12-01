# ui-fix-modes: the text and FT8 screens as the mockup shows them (report)

Main `ui-fix-modes` cd49788 (panelsim) and this report; fork `ui-fix-modes` 95d92a4a (base 9b6675ef). No ARM build, no device, `firmware/` unchanged (no `make check test`).

1. Scope and waterfall (fork 95d92a4a, main cd49788): `UiSpectrum_Redraw` returns while `Pmr171UiModes_Up()`, beside the band list's check, inside its `PMR171_CAT` guard (the board's rx image builds with it). panelsim now builds `ui_spectrum.c` with `PMR171_CAT` too (`CAT_FILES`; no stubs needed); both pictures are now free of UHSDR's drawing. The entry clear was already there (`draw()` fills the screen); the driver's CS wait (`PMR171_SPI_WAIT`) ends any panel DMA run first.
2. FT8 (fork 95d92a4a): "TX even: off" / "TX odd: off" on the strip 206-228 (redrawn when A/B changes the parity); "(none yet)" alone; the key line at the mockup's 228-240, keys amber bold, shown 5 s from the key that opened the screen.
3. Text (fork 95d92a4a): the S-label right on the frequency line from `sm.s_count`, in 11 bold (there is no 15 px bold font); 10 rows. AFC left out: no decoder reports one.
4. Small spectrum: not done. Blocked: with the screen up, `UiSpectrum_Redraw` skips `UiSpectrum_RedrawSpectrum`, which is also where the FFT is scaled into `sd.FFT_Samples` and `sd.waterfall`, so no fresh data exists to draw from. It needs a split in `ui_spectrum.c`: the data step keeps running while the screen is up, and only the draws stop.

Checks: panelsim `check.py` 16/16 scenes, 0 new fork warnings, on main cd49788's tree (run on the same content just before the commit) with fork 95d92a4a. `compare.py` run; `cmp_text.png` and `cmp_ft8.png` checked by eye.

Still differs (sim data aside): text: the strip lacks filter width ("800"), AFC and the clock; S-label size 11 vs 15; the "Spectrum: in a later image" placeholder where the mockup has the zoomed waterfall strip; the key line in the sim shows a message ("MENU send: off, RX only"), not the keys. FT8: no clock on the strip; the key line has "◀▶ sort" where the mockup has "press answer" and "MENU CQ" (this image answers nothing).

Next: item 4, the data/draw split in `UiSpectrum_RedrawSpectrum` (keep the FFT and waterfall line work, skip the draws while `Pmr171UiModes_Up()`), then draw the centre 1/8 of `sd.waterfall`'s lines into 0-320 by 40-80 with the passband edges in amber; then the strip's width and clock.
