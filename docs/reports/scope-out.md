# scope-out: the scope's labels and zoom from the model, UHSDR's scope and waterfall drawing out of the image (purge D7, step 3)

Branch `scope-out` in both repositories. Running record; final counts below once checked.
- Code (fork): ui_spectrum.c's old drawing behind `PMR171_SCOPE_NEW` (ui_spectrum.h: PMR-171 and not `PMR171_SCOPE_OLD`); the glue (`pmr171_scope_glue.c`) gains `Pmr171Scope_Waterfall` (line store and scroll), `Pmr171Scope_Labels` (`scope_labels`), `Pmr171Scope_Clear`, and `UiSpectrum_Pmr171Zoom` (`scope_zoom_row`, passband from `scope_filter`). `UiSpectrum_RedrawSpectrum` keeps its FFT steps as `UiSpectrum_Pmr171Spectrum`; `UiSpectrum_Pmr171Area` keeps CreateDrawArea's grid rows and colours.
- Main: `tools/legacy-symbols.txt` gains 15 `D7s` names (`UiSpectrum_DisplayFilterBW` was listed already, D7); `PMR171_SCOPE_OLD=1 tools/build-uhsdr.sh firmware-pmr171` builds the old drawing back and its legacy check skips the D7s lines; the negative test also needs `UiSpectrum_DrawWaterfall` (a D7s static) named.
- Brief and code differ: `UiSprectrum_CheckNewGraticulePos` is layout, not drawing (UiSpectrum_ResetSpectrum sets the scope and waterfall split with it; the default build failed to link without it), so it stays in the image and off the list.
- Next: default build, the PMR171_SCOPE_OLD build, panelsim against the base, make check test.
