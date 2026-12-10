# purge-map-2: the UHSDR code still linked, and jobs 9 onward

Running record (draft). ELF `build/flash/store-16-9de6ba87.elf` (main 9de6ba87 in store-16), fork read at 0829f4cd. Static only: `nm -S -l`, `readelf` compile units, and the fork's sources with the PMR-171 build's `#if` lines resolved (`-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40 -DPMR171_CAT -DPMR171_BOARD`, `tools/build-uhsdr.sh:182`).

- Bank 1 (`rom` 0x08020000, 896 KB): `.text` 832,704 + `.ARM.exidx` 8 + `.data` 3,868 = 836,580 B used, 80,924 B free (floor 65,536). Bank 2's `rom2` (sectors 8-9): `.bank2_ro` 246,019 of 262,144 B, 16,125 free; sectors 10-13 hold the stores (linker script `arm-gcc-link_h7_pmr171.ld:62-67`).
- Bank 1 symbols by origin (819,910 B summed): `drivers/pmr171` 232,960; UHSDR files 186,170; tables with no source line 158,973; `firmware/` 158,856; libc and gcc 58,159; HAL 24,792.
- Brief vs code: the PA bias setting no longer loads (`ui_configuration.c:189-191`, `#ifndef PMR171_BOARD` since legacy-startup); its CW twin `ts.pa_cw_bias` (store id 153) still loads and nothing reads it.

Next: totals by verdict, then § 4 of `docs/legacy-purge-plan.md`.
