# TX range: the three choices checked against the owner's words

Release 1.0 item 27, 22 Dec 2026. Branch `txrange-check`, host tests only: no radio, no TX.

## What the code does

`txp_check` (`firmware/txpolicy/txpolicy.c`) answers in this order: the TX range's bound, the filters the switch selects (key-ups only), TX lock, then Regional's region. `Pmr171TxPolicy_CheckTx` asks `txp_check_tx_cal`, which refuses first on an unknown board or a missing calibration.

| Choice | What it allows |
|---|---|
| Filters (the default) | A span inside one row of `txp_hw_bound`, on the band-pass entry and low-pass setting that row was made from |
| Regional | As Filters, and also inside one row of the region's band plan or its other services (`txp_services`); refused with no region set |
| Wide open | Skips `txp_hw_bound` and the filter match; the switch must still pick a filter, inside the build's `TXP_WIDE_LO`-`TXP_WIDE_HI` |

The span is the dial plus the mode's width (`txp_mode_span`): CW 200 Hz each side, SSB 3 kHz on its side, data 3 kHz each side, AM 5 kHz, FM 8 kHz. Regional's other services and what Wide open covers are described in the manual, chapter 5, TX range and region.

## Against the owner's words

| The owner's words | Found |
|---|---|
| Filters is the default | Yes: `txp_settings_default`, and `TXP_RANGE_FILTERS` as the stored setting's default (`ui_configuration.c`) |
| Regional is the region's bands inside the filter bound | Yes: the bound is checked first, then the region |
| Regional also covers the region's other services | Yes: `txp_services`, one table per region, checked by `t_services` |
| Wide open skips the bound | Yes, with the filter match; nothing else is skipped |
| The SWR trip and the other protections hold in all three | Yes: `txpr_in_t` has no TX range input; the new test shows each one refusing in all three |
| TX lock separate and off by default | Yes, and it refuses in all three choices |
| Model-keyed tables | Not fully: see Gaps |

## Ham band edges per region, Regional and Filters

`t_band_edges` pins every row (kHz unless marked). For each mode whose span fits, the lowest and highest dial and the middle are allowed in Regional and Filters; one hertz past either edge, Regional refuses and Filters answers as the bound does. Wide open allows every edge.

| Band | ITU 1 | ITU 2 | ITU 3 | Canada | US |
|---|---|---|---|---|---|
| 160 m | 1810-2000 | 1800-2000 | 1800-2000 | 1800-2000 | 1800-2000 |
| 80 m | 3500-3800 | 3500-4000 | 3500-3900 | 3500-4000 | 3500-4000 |
| 60 m | 5351.5-5366.5 | 5351.5-5366.5 | 5351.5-5366.5 | five channels | five channels |
| 40 m | 7000-7200 | 7000-7300 | 7000-7300 | 7000-7300 | 7000-7300 |
| 30 m to 10 m | the same in every region | | | | |
| 6 m | 50-52 MHz | 50-54 MHz | 50-54 MHz | 50-54 MHz | 50-54 MHz |
| 2 m | 144-146 MHz | 144-148 MHz | 144-148 MHz | 144-148 MHz | 144-148 MHz |
| 1.25 m | none | 220-225 MHz | none | 220-225 MHz | 219-220, 222-225 MHz |
| 70 cm | 430-440 MHz | 430-440 MHz | 430-440 MHz | 430-450 MHz | 420-450 MHz |

The 60 m channels are 2.8 kHz wide, centred on 5332, 5348, 5358.5, 5373 and 5405 kHz: CW fits, a 3 kHz SSB span doesn't. 1.25 m is outside every row of the hardware bound, so Regional and Filters refuse it in every region ("Outside Filters"); the test pins these four rows as the only ham rows outside the bound. This job did not check the plan values against the regulations.

## Gaps

No gap in the three choices themselves, so no code change. One gap beside them: the hardware bound (`txp_hw_bound`, `txp_hw_path`) is one table for the PMR-171, not keyed by model id and board variant as `txprotect` and `rfp_board` are. Held for now: `txp_check_tx_cal` refuses every key-up on a board `rfp_board` doesn't know, so another model can't key on this bound. Not fixed here: the TBR-119's and Q900's filter bounds aren't known, and the change reaches `txp_check`'s callers and the glue test stubs. The region plans and the choice don't differ by model. Next: a bound table keyed by model and variant, picked from `rfp_board`'s match.

Not gaps: every V/UHF key-up is refused in all three choices until `PMR171_VU_CONFIRM` is set after a keyed read (`Pmr171TxSwitch_VuRefused`). In Wide open, the board's TX path table (`txswitch`) still refuses where it knows no path ("TX path not known here"). CAT 0x54 sets the region in the stock's numbers; Canada and the US read back as 2, and writing 2 leaves them as they are.

## Tests

`build/test_txpolicy` on 2ae8155e8: `t_band_edges` and `t_protect_all_ranges` added, all pass. With the 20 m top edge moved by 1 kHz in the plan, 37 checks failed; restored. The binary now also links `txprotect`, `meters`, the expander and `eepromcal`. No firmware code changed, so no firmware build.

## What only a radio can show

That the menu's TX range and Region reach the key-up path, with the refusal text on screen, in each choice; that the bound's rows (`docs/reports/tx-bound.md`) match the filters the switch really selects; and the protections tripping on a keyed radio in each choice.
