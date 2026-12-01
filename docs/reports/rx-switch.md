# rx-switch: receive band and filter switching on the expanders, with the board variant traced

Roadmap item 10. Static reading of the stock image only: no device, no `openocd`, no flashing.

## Commits
- Here (`rx-switch`): `7846050` `firmware/rfpath`, `firmware/test/test_rfpath.c`, Makefile; `cb1b77a` `docs/hardware-reference.md`; this report.
- Fork (`rx-switch`): `32965992` glue, filter selection, model setting and menu, Makefile; `8d53ed56` the switch installed from board start-up and the setting moved into `radio_management.c` (panelsim compiles the config and radio code without the expanders, and its link failed on the first version).

## Variant source (stock, static)
| byte | what it is | set from | conf. |
|---|---|---|---|
| A `+0x5cf` | table set and wiring | saved setting id 485 (default 1), overwritten at start-up (`0x0806d250`, after the expander start-up) by a direct read of bus address 0x4C (7-bit 0x26: row 0, not expander 6; expander-audit) input port 0 bits 6-7: 0 gives 2, 1 gives 3, 2 gives 1, 3 keeps the saved value | two |
| A on our board | 2 | wrong chip (expander-audit): the read is row 0's, whose bits 6-7 are inputs; not known | - |
| B `+0x5a2` | the model identity | saved setting id 63 (default 0, 0-8); its menu sits beside the brand names; CAT 0x67 sets it from a data byte, clamped 0-7. Index 6 is likely PMR-171 (guess, name order) | two |
| `+0x5bd` | the region | saved setting id 34 (default 3): 0 ALL, 1-3 ITU regions, 4 AIR; CAT 0x54 sets it, clamped 0-4 | two |
- Whether the HW_VERSION straps sit on those exp 6 pins, and which inputs read the straps, is still open.
- Low-pass sequence (two anchors): bit 10 set first and never cleared; per coil, bits 12-15 written one bit at a time, bit 11 low, `HAL_Delay(10)` (10-11 ms), bit 11 high; no wait between coils, about 45 ms per change. The stock pulses only when the table entry differs from the last one, and the same holds for the band-pass bank and exp 3 bits 2-3. At start-up it pulses setting 2 once.
- Corrections to the rf-switch reading: the A-above-1 pattern for 330-480 MHz is 0x322 (not 0x321); the override ranges are 225-275 MHz (AIR) and 219-320 MHz (A above 1); exp 3 bits 2-3 aren't written at all for models 0-2 with A 1.

## The module (`firmware/rfpath`, portable C11)
- `rfp_target(hz, variant, flags)`: low-pass setting 0-7 or "leave" (from 108 MHz up), band-pass entry, the expander 7 pattern (bits 0-9, plus bit 3 or 13 above 108 MHz) and exp 3 bits 2-3. Tables in our own form: low-pass edges 2.7, 4.6, 8, 15, 22, 30, (70), 108 MHz; band-pass edges and two pattern sets; the overrides in the stock's order. A variant out of range (A not 1-3, model above 7, region above 4) and an exp 6 read of 3 give `RFP_BAD_VARIANT`.
- `rfp_lpf_coils(setting)`: 11, 9 or 10, 8, then 2,0 / 3,0 / 3,1 / 2,1 / 6,4 / 7,4 / 7,5 / 6,5.
- `rfp_apply`: low-pass, then band-pass, then exp 3; each only when it changed. `rfp_lpf_setting` gives the setting last pulsed in full, or `RFP_LPF_UNKNOWN` before the first or after a failed pulse (the TX bound check, roadmap 20, reads it through `Pmr171RfPath_LowPass`).

## How TX-side bits stay out of reach, and how the tests prove it
- The module only calls `expander_set`, on expanders 3 and 7, with masks inside exp 3 bits 2, 3, 10-15 and exp 7 bits 0-9, 13. The TX-side mask in `firmware/expander` is unchanged and would refuse anything else.
- `test_rfpath` runs the real `expander` and `softi2c` code on a bus decoded from the hook levels (eight PCA9555 output registers, each port updated at its byte's ACK). After every port update it checks every TX-side bit is at its start-up level and no bit outside the two masks has moved.
- Tables: every edge (edge - 1 Hz and the edge), one frequency inside each band, for A 1, 2 and 3, against tables written out again in the test; eleven override cases.
- Sweep: 960 variants (A 1-3, model 0-7, region 0-4, all 8 flag sets), 0.1 to 1000 MHz and back in 50 kHz steps: 18560 changes, 0 TX-side moves, 0 foreign bits, 0 refusals.
- Coils: for each setting the strobe's falling edges (with bit 10 high) carry exactly the documented four coils, each wait is 10 ms with the strobe low, the strobe ends high, and the same setting again pulses nothing. A missing expander 3 gives `RFP_IO` and `RFP_LPF_UNKNOWN`.
- Unknown variants: four bad variants, NULL, and an exp 6 read of 3 refuse.
- Mutations, run once and not committed: an expander 7 write with bit 14: the foreign-bit check fails; a write to exp 2 bit 4 instead of the bank: 25 failures (refusals).

## Fork (`PMR171_BOARD` only; upstream targets unchanged)
- `RadioManagement_SetHWFiltersForFrequency` calls `pmr171_rfpath_switch` (installed by `Pmr171RfPath_Init` from board start-up, after the expander start-up) and returns; a filter change restarts NR as upstream does.
- A is read on the first frequency change, from exp 6 (wrong: the stock reads row 0, expander-audit). B is the new saved setting `EEPROM_PMR171_RFPATH_MODEL` (434), menu Configuration > "RX Filter Model", **no default: until it is set to 0-7 nothing is switched** and the filters stay as the start-up left them.

## Defaults I chose
- Flags 0: the stock's flag `0x2405e1ec + 1`, its mode-5 condition and its "called with 3" (exp 3 bit 3) aren't traced, so exp 3 bit 3 stays low and the wide VHF/UHF overrides are off. Region passed as 0 (ALL); with flags 0 it only matters for model 0.
- One write sets the coil number with bit 10 and bit 11 high, so no coil is driven while the number changes (the stock's first change can drive coils 0, 1 and 3 briefly). On a failed pulse the strobe is put back high.
- Bit 13 is cleared below 108 MHz (the stock never clears it). No setting-2 pulse at start-up: the first tune pulses.
- The 45 ms of waits run in the frequency-change path, as in the stock.

## Checks (fork `8d53ed56`, here `cb1b77a`; module and tests unchanged since `7846050`)
`make -C firmware check test`: 5 test programs pass (test_rfpath as above; test_expander 200000 fuzz calls, 0 write cycles, 0 glitches). `both`: bootloader 5 warnings, firmware 40. `firmware-pmr171`: 39 warnings, layout, EEPROM and pin checks ok (20 pins), both negative tests ok. `firmware-pmr171-negtest`: fails its pin check (PA9, PG4), ok. `firmware-pmr171-boot`: pins ok, 11 of 11. panelsim 5/5 scenes; pinmap 84/85, pass.

## What an SWD read would settle
1. On this unit after start-up: `+0x5cf`, `+0x5a2`, `+0x5bd`, the exp 6 input register, and `0x2405e1ec`.
2. Exp 3's output at rest after a tune (bit 10 high, bit 11 high), to confirm the enable and active-low strobe reading; a scope on one coil for the pulse width.
3. The mode byte `+0xb3` and `+0x1e6` in FM on VHF, for the wide overrides.

## Docs now out of date
- `docs/roadmap.md` item 10; `docs/reports/rf-switch.md` (0x321, 223-273 and 218-319 MHz). The brief's "variant B values 0-6": the setting takes 0-8, CAT 0-7.
- `docs/stock-firmware.md` could list the model setting's effect on the RF path.

## Next
- The owner or an SWD read picks the model value (6 if this unit is set as a PMR-171); then a device run checks receive across the bands.
- Trace the three flag conditions and the straps' inputs; the TX bound check (roadmap 20) reads `Pmr171RfPath_LowPass`.
