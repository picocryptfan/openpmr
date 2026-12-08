# app-text: the TEXT tile and FT8's BAND list (app series 4)

Main `7d83ecfe`, fork `f4644ade` (branch `app-text` in both). Brief: `docs/briefs/app-text.md`.

- **TEXT tile** (tile 12, `UA_K_TEXT`): closes the apps and sets the last text mode heard (CW, RTTY or PSK31, all in this image; CW when none was used yet), through `Pmr171ModeKey_Set`; the modes glue then opens the mode's own text screen (`UM_H_TEXT`), as for a mode change. While sending or tuning it says "Not while sending or tuning". Leaving: MENU held puts the mode back; a mode change keeps the one picked; tuned, nothing put back. The dial is never changed.
- **Reused**: FT8's return record (`ua_ft8_t` gained `to`, the mode the tile set; `ua_ft8_end` and the glue's `ft8_back` now compare with it), `Pmr171ModeKey_Now/_Set`, the text screen and its open in `pmr171_uimodes_glue.c`. Nothing drawn is new. The last text mode is noted in the apps glue's poll (any path: keys, CAT, the app).
- **BAND in FT8**: `uk_band_hz(band, mode)` gives the band's FT8 dial in FT8 (FT4 too), else the band's default; the list shows it and a pick tunes to it (2 m 144.174, 40 m 7.074). 70 cm has no FT8 dial and keeps 433.000. Found on the way: the band jump loads the new band's memory, which could change FT8 to LSB; a pick made in FT8 now puts FT8 back after it (`pmr171_uikeys_glue.c`).
- **Tests**: `test_uiapps` gained `test_text` (13 checks); `test_uikeys` gained 6 BAND checks (FT8 on 40 m, 2 m, 70 cm; USB and CW on 2 m; `uk_band_hz` ends). Both fail to build before (`UA_K_TEXT`, `uk_band_hz` missing). test_uiapps 22,756 checks, uikeys 12,752, 0 failed.
- **Panelsim**: new scene `tiletext`: from USB, the tile opens the CW text screen, MENU held gives the apps on USB, the tile again gives the text screen (the frame).
- **Checks**: pending (one chain on the commits above).
- **Next**: wait on the chain (`$CLAUDE_JOB_DIR/tmp/at-1/sum.txt`), then fill in Checks.
