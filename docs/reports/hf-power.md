# hf-power: the HF power steps by the stock's rule (8 Dec 2026)
Brief `docs/briefs/hf-power.md`. Main `hf-power` (base f4c97774), fork `hf-power` (base 09f524e1). Static reading only: no device, no openocd, no key-up; listings outside the repository, deleted. No value of this radio is in the repository.

## Variant and rule (source: the SWD dump's app, `tools/stock-ana.sh`, high)
- Variant: ours is the stock's `ts+0x5cf`. Both decode expander 0 input bits 6-7 as 0 → 2, 1 → 3, 2 → 1 (`rfp_variant_a_from_inputs`, HWR "Variant bytes"); `rfp_board_identify` keeps that value (`rfp_board.c` matches `r->a == in->a`). Bits 3: the stock keeps its saved value, ours leaves the board unknown (receive only). This radio reads 2.
- Rule, `0x08045978`, HF branch `0x08045cd6` (the `0x0804ee70` test false), literals 100.0f, 0.55 (double) and 0.55f read from the image: A 0-2: f = u16 `0x24017014+0x286+2i` / 100 x 0.55; A 3 and up: f = byte `0x24017418+0x154+20i+k` / 100 x 0.55, k from `0x08048dd8`. Then A 2 alone, when `ts+0x142` and `ts+0x5b0` are both 0, x S0 x 100/20/100 (range 0) or S1 x 100/10/100 (range 1); range 2 (id 12 allows 0-2) multiplies by 0.0 (`0x08045e74`, no drive), and ours refuses it; model byte `ts+0x5a2` 7 takes (S0-100)/100 instead (not this model). f > 0.55 stores 0.55.
- Not identified: what `ts+0x142` and `ts+0x5b0` are; when either is set the stock skips the S factor (more drive). Ours always applies it, so never more than the stock.
- The u16 row: the settings descriptors at `0x080e6464` (24 bytes: kind, id, address, default, min, max) give store ids 510-520 for i 0-10, 524 for 11, none for 12 and 13, 525 and 526 for 14 and 15, none for 16; each 0-250. Defaults: 50 for 510-519, 100 for 520 (`0x080e75a4`), 524 (`0x080e75bc`), 525 and 526; our code uses no default (hf-review finding 4). The stock loads them with the other settings from the serial EEPROM image (u16 at 2 x id).
- Table B: the 0x2a8-byte block `0x24017418` read raw from chip address 0x1000 (`0x0804a394`: address 0x1000, then 0x1800 and 0x2000 for other blocks); table A is its first 17 x 20 bytes, B the next. On variant A 3 and up, table A's byte for the band and power step is also sent, x 0.5 dB, to a step attenuator on PF0-PF2, in receive (`stock-376-pins.md`, static V3.7.6).

## Import (main 79284870)
`eepromcal_extract_hfp`: the row from the checked image (`eepromcal_check_board`), a value over 250 unset; B from a separate read-only read of 0x2a8 bytes at 0x1000 (`eepromcal_read_at`), all or nothing, each byte 0-100 (ours: more asks past the cap; a blank chip reads 0xFF). Keyed by model (the PMR-171 row, any variant); another model loads nothing. Not loaded or out of range: `eepromcal_hfp_factor` returns 0 and the key-up is refused, "TX off: TX values not known".

## Mapping (fork 38b09af8)
Our five levels by mW: full → the top step (20 on range 0, 10 on range 1), 5 W → 5, 2 W → 2, 1 W → 1, 0.5 W → 1 (the fold-back's level: the lowest step that drives). The range is the imported `ts+0x128` (id 12). On this radio (A 2), f = row[i] x 0.55 x S/top. The screen still shows UHSDR's labels (FULL, 5W, 2W, 1W, 0.5W) and the link's STATE `power_dw` the level's mW / 100 (0 for full): neither is measured watts. Other models and VHF/UHF keep UHSDR's factor; no TX check, protection, default, `PMR171_DAC_VU` or `PMR171_VU_CONFIRM` changed.

## Check struct (main 95621c03)
`txsw_cal_check_t` gains `float hf_pf[5]` at bytes 52-71 (our levels in order, -1 refused or not this rule); size 52 → 72, magic stays `TXC1` (bytes 0-51 unchanged). Filled for `pmr171_txcal_check` (14.2 MHz) and `pmr171_txcal_check40` (7.1 MHz). In the ELF: `pmr171_txcal_check` 0x24054a74 (72 bytes; `hf_pf` from 0x24054aa8), `pmr171_txcal_check40` 0x24054a2c. New RAM: `pmr171_hfp` 376 B, `pmr171_hfp_blk` 680 B.

## Tests (`test_hfp`, `test_read_at` in `test_eepromcal.c`, made-up tables)
Each failed with its code taken out (scratch copies): S factor line removed (6 checks), cap removed (2), row range check removed (3), mapping clamp removed (2), k = S (3), B's b_ok check removed (1), B's range check removed (2), read_at ignoring the address (1).

## Checks (main 95621c03 + fork 38b09af8; final main adds only the panelsim stub and docs)
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, 36 warnings, layout, eeprom, nor and pins ok, bank 1 88,832 B free (floor 65,536). ELF `/home/user/Work/pmr171-open-source/build/flash/hf-power-38b09af8.elf` (9,364,876 B, exists).
- `firmware-pmr171-rx`: rc 0, 36 warnings, layout, eeprom and pins ok, bank 1 154,968 B free. `node --test web/test/`: rc 0, 265 of 265 pass.
- `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0, no FAIL line, no suite with a failure (`firmware/` is the same at main 78946018).
- panelsim: the first run failed its main build (undefined `Pmr171EepromCal_HfFactor`): stub added (main 78946018). Rerun on main 78946018 + fork 38b09af8: 111/111 scenes pass, 0 warnings; its rc was not captured (run detached without it).

## Next
The coordinator merges both branches (main 78946018 and this report, fork 38b09af8). Read `pmr171_txcal_check.hf_pf` over SWD in receive, then compare a key-up at the lowest power with the stock's `ts+0x44`.

## Fixes (hf-fix, brief `docs/briefs/hf-fix.md`, after `docs/reports/hf-review.md`)
- Finding 1 (main cb25d5ea): `eepromcal_hfp_smax` is the stock's saved top, 20 on range 0 (id 585), 5 on range 1 (id 584) (`eepromcal.c:467`); the divisor stays 20 or 10, `eepromcal_hfp_sdiv` (`:481`, used at `:509`). FULL on range 1 now asks S 5 (row x 0.55 x 5/10); S over 5 on range 1 is refused. Test `test_eepromcal.c:534` (range 1 at full gives S 5's factor) and the changed mapping checks (`:553`, `:576`, `:579`) failed before (a scratch copy with the old top 10: 4 failures). Two older checks that asked S 10 on range 1 for A 0 and A 3 now ask S 5. The Mapping section above (full → 10 on range 1) is superseded.
- Finding 3 (main b1640ba7, fork c8af8bdb): `eepromcal_hfp_path` (`eepromcal.c:472`) gives -1 (TX values not known) when the board isn't known and the TX row's model (`pmr171_rfpath_model`, as the TX switch's `row()`) is the PMR-171 on HF; `Pmr171EepromCal_HfFactor` (`pmr171_eepromcal_glue.c:42-50`) returns it, so the key-up is refused and the factor is 0. Test `test_eepromcal.c:582-586`; `:582` failed before (old rule: 1 failure).
- Finding 4 (main 1197c840): `eepromcal.h:177-185` and the Variant and rule section above: range 2 refused; defaults 50 for 510-519, 100 for 520, 524, 525, 526. Finding 2 (labels) waits for the owner.
- Checks on main 1197c840 + fork c8af8bdb (later main commits are docs only): `firmware-pmr171` rc 0, 36 warnings, layout, eeprom and pins ok, bank 1 88,800 B free (floor 65,536); ELF `/home/user/Work/pmr171-open-source/build/flash/hf-fix-c8af8bdb.elf` (9,364,836 B, exists), `pmr171_txcal_check` 0x24054a74 (72 B). `firmware-pmr171-rx` rc 0, 36 warnings, layout, eeprom and pins ok, bank 1 154,952 B free. panelsim rc 0, 111/111 scenes. `node --test web/test/` rc 0, 265/265. `make -s -C firmware check test FLASH_SRC=/nonexistent` rc 0, no FAIL line.
