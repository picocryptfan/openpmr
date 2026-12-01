# ui-fix-modes: the text and FT8 screens as the mockup shows them (report)

Main `ui-fix-modes` (this report only), fork `ui-fix-modes` 95d92a4a (base 9b6675ef). No ARM build, no device, `firmware/` unchanged (so no `make check test`).

## Done (fork 95d92a4a)

1. Scope and waterfall: `UiSpectrum_Redraw` returns while `Pmr171UiModes_Up()`, beside the band list's `Pmr171UiKeys_Covers()`. **Not seen working in the sim**: that check sits inside `#if defined(PMR171_CAT) && defined(PMR171_BOARD)`, and panelsim builds `ui_spectrum.c` without `PMR171_CAT` (`tools/panelsim/mainbuild.py` `CAT_FILES`), so the sim still shows the scope and waterfall over both screens. The entry clear was already there (`draw()` fills the whole screen); the driver's CS wait (`PMR171_SPI_WAIT` in `UiLcdHy28_SpiLcdCsDisable`) ends any panel DMA run before it.
2. FT8: "TX even: off" / "TX odd: off" on the panel strip 206-228 (redrawn when A/B changes the parity); "Receive only" gone, "(none yet)" alone; the key line moved to the mockup's 228-240, keys amber bold, and shown for 5 s from the key that opened the screen (labelsOn).
3. Text screen: the S-label right on the frequency line from `sm.s_count` (as the main view's), in 11 bold (no 15 px bold font exists); 10 rows (baselines 103-211). AFC left out: no decoder reports one.
4. Small spectrum: not done, calls ran short.

## Checks

panelsim `check.py` on fork 95d92a4a: 16/16 scenes, 0 new fork warnings. `compare.py` run; `cmp_text.png`, `cmp_ft8.png` looked at.

## Still differs

- Both: UHSDR's scope dots and waterfall still drawn in the sim (item 1 above); on FT8 the waterfall covers the TX line. In the text screen the "Spectrum: in a later image" placeholder shows under the scope dots.
- Text: the strip lacks filter width ("800"), AFC and the clock; the S-label is 11 px, the mockup's 15 px; the key line shows a message ("MENU send: off, RX only") instead of the keys in the sim.
- FT8: the key line in the sim shows "◀▶ sort" where the mockup has "press answer" and "MENU CQ" (the image answers nothing); no clock on the strip.

## Next

Move `Pmr171UiModes_Up()` out of the `PMR171_CAT` guard in `UiSpectrum_Redraw` (under `PMR171_BOARD` alone, with the declaration), if the board build links `pmr171_uimodes_glue.c` without `PMR171_CAT`; or add `ui_spectrum.c` to panelsim's `CAT_FILES`. Then `check.py`, `compare.py` and look at both pictures again. Then item 4, the small spectrum from UHSDR's FFT data.
