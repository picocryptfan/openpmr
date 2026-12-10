# purge-map-2: the UHSDR code still linked, and jobs 9 onward

Plan: `docs/legacy-purge-plan.md` § 4. ELF `build/flash/store-16-9de6ba87.elf` (main 9de6ba87, branch store-16); fork read at 0829f4cd. Static only: `nm -S -l`, the ELF's compile units (`readelf`), and the fork's sources with the build's `#if` lines resolved for `UI_BRD_OVI40 RF_BRD_MCHF RF_BRD_OVI40 PMR171_CAT PMR171_BOARD` (`tools/build-uhsdr.sh:182`; other conditions kept both ways). No build, no radio.

- Bank 1 (`rom`, 896 KB from 0x08020000): `.text` 832,704 + `.ARM.exidx` 8 + `.data` 3,868 = 836,580 B, 80,924 B free (floor 65,536). Bank 2 `rom2` (sectors 8-9): 246,019 of 262,144 B, 16,125 free; sectors 10-13 hold the stores (`arm-gcc-link_h7_pmr171.ld:62-67`).
- Bank 1 by origin (819,910 B in sized symbols): `drivers/pmr171` 232,960; UHSDR's tree 186,170; `firmware/` 158,856; tables with no source line 158,973; libc and gcc 58,159; HAL 24,792.
- Totals for UHSDR in bank 1: keep 292,522 B (code 186,170, named tables 106,352: FreeDV 90,304, filters, windows and DDS 16,048); replace 320 B measured (`SerialEEPROM_eepromTypeDescs`) plus inlined text calls; remove 0 B measured (what goes is inlined branches or compiled out of the TX image). Remove in bank 2: 480 B (20 store rows). Not placed: 36,333 B in 617 bank 1 symbols with no source line.
- Brief vs code: `ts.pa_bias` no longer loads (`ui_configuration.c:189-191`, since legacy-startup); its CW twin `ts.pa_cw_bias` (id 153) loads and nothing reads it (R2).
- Settings that load and drive nothing: 20 UHSDR store rows (R1); and three of ours that only the settings glue reads, dBm, frequency font, PTT on RTS (R4: not purge; the stock shows dBm).
- Menu ids: the 16 UHSDR ids left in `pmr171_menu_glue.c` (1,360 B) are reached by the key panels (`pmr171_uikeys_glue.c:444,473-474,693-695`); a per-id check against the panel table was not done. `ts.menu_mode` has no setter but start-up's 0 and 22 reads (R3).
- E1: unchanged since 7 Dec (`ConfigEntryInfo` 11,904 B in bank 2, 496 rows of 24 B). T3: 101 `PMR171_RX_ONLY` lines, 0 B in the TX image.
- `codes0`/`codes1` (81,920 B), a guess in § 1, are FreeDV 700D's codebooks (`codebooknewamp1.c:11,526`): keep while 700D is offered.

Jobs, in order (all wait for keep-audit's findings; remove items a stock firmware uses or shows are checked with keep-audit first):
9. `menu-mode-out` (R3): bytes inlined, the build measures; risk low-medium.
10. `font-names` (D4r): 61 calls; risk low.
11. `legacy-rows` (R1, R2): 480 B of bank 2; risk medium, xhigh review for `pa_cw_bias`.
12. `eeprom-type` (E2r): 320 B of bank 1; xhigh review (calibration read).
13. `rx-only-out` (T3): 0 B; needs the owner's word.
14. `store-own` (E1): design first (xhigh); bytes not known.

What's left: UHSDR's code in bank 1 is in use (DSP, FreeDV, USB, board, TX, store); jobs 9-13 free little, so bank 1 room has to come from elsewhere. Power level paths stay (the PA key's Power panel only stores, `firmware/uikeys/uikeys.c:83`).
Confidence: the reader scan counts names in compiled files with comments out; access through a pointer to a struct other than `ts` would be missed (the touch rows' code is already on the guard list, K4).
Next: the coordinator reviews and merges; jobs 9 onward after keep-audit.
