# panel-fix: three receive-only images for the black screen, the fan, SPI2 in the pin record

Branch `panel-fix` in both repositories: here from master d82b701, the fork from `spi-speed` 44a41d89 (paths under `uhsdr/mchf-eclipse/`). No device calls.

## Items
1. Image A, fork aafc5dc6: `MasterKeepIOState` ENABLE in `MX_SPI2_Init` (`basesw/ovi40-h7/Src/spi.c`); `UiLcdHy28_SpiInit` re-inits the same handle (`hspiDisplay` is `hspi2`) without touching the field, so AFCNTR stays set. Diag words 14-15: exp 0's input port after `Pmr171Expander_PanelReset` (pins | read status << 16 | done << 24) and SPI2 `CFG2` after the panel start-up. Runner: `DIAG_WORDS` 16, decoded in `screen_lines`; tests `test_diag_decodes_two_reads`, `test_diag_panel_reset_failed` extended. The runner now refuses `diag` on an image whose `pmr171_diag` is under 64 bytes (all images before A).

## Next
Item 1 committed; build A next.
