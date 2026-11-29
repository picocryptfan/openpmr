# cw-cat: the CW panel's settings, and the CAT commands bw-cat-trace read

Brief: `docs/briefs/cw-cat.md`. Branch `cw-cat` here (from `8586a18`) and in the fork (from `pmr171` at `72687a85`). No device, no flashing. Written 29 Nov 2026 UTC.

## Commits
- Here: see the list below (items 1 and 3).
- Fork: not yet.

## Items
1. `firmware/rxpanel/cwpanel.[ch]` (new, rxpanel's row shape): KEY MODE 0-2 (AUTO-L, AUTO-R, KEY, wraps), STG 0-15, STF 400-2000 step 10, delay 0-50, 0x33 (d + 1 in 1-5, then 1-2), practice 0-1, speed 5-48 (0x35 and 0x08), decode 0-1, threshold 1-50; `cwp_from_cat`, `cwp_to_cat` (0x2E bytes, key mode 1/2/0), `cwp_step`, `cwp_show`. `rxp_param_byte`: the receive controls' 0x2E bytes. Test: `test_cwpanel` (new; fails without the module): table, edges, step and wrap, 40 CAT cases, a round trip for every value in range, 6 commands that are not CW levels, the display strings, the receive 0x2E bytes.
3. `firmware/cat`: 0x2F-0x37 pass the wire byte through (0x31, 0x32 no longer clamp here: cwpanel does); 0x2C passes d0; `enum cat_param_pos` documents 0x2E's 30 bytes beside `fill_params`; `cat_power_scale`, `cat_power_percent`, `cat_power_range_step`; 0x55-0x64 through new hooks `cal_get` and `cal_set` with `cat_cal_id` and `cat_cal_offset`; d17 truncated. Test: `test_cat` `t_cw_cat` (fails on the base: the functions and enum don't exist): each 0x2F-0x37 passed through and echoed, 0x2C 7, 0x28 255 gives 100, the scale (100 gives 10 and 20), the range step, each 0x2E position, the get and set reply per id, 0x5A echoes, no hook no reply, d17 1299 mV gives 12.

## Next
Fork glue: CW levels on UHSDR's fields, practice id 489, `fill_params`, 0x28 and 0x2C, 0x55-0x64.
