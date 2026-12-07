# tx-enable-2: the calibration import on a blank type byte (UTC 7 Dec 2026)

- **Fix** (main `9687d6c8`, fork `11821965`): `eepromcal_check_board` (firmware/eepromcal/eepromcal.c) takes byte 0 = 0xFF with byte 1 = 0x00 as the type from `type_rows`, keyed by model id and board variant A: PMR-171 {6, 2} 16; Q900 (0) unknown; TBR-119 no row (id unknown), so both keep refusing (0x12), as does any other byte 0 outside 13 and 15-19. The glue passes `pmr171_board.model` and `.a` (set by `Pmr171Expander_Init` in `Board_InitFull`, before the import). Still read only: no new bus call.
- **Strict ranges**: `eepromcal_import` runs the 73 ids and the 46 band ids; on a blank-type chip one value out of range imports nothing: result 0x15 (`PMR171_EEPROMCAL_CHECK + EEPROMCAL_OUT_OF_RANGE`), `pmr171_eepromcal_bad_id` the stock id, TX refused ("No calibration found: TX off"). A typed chip keeps the per-id rule (flagged, default kept).
- **Ranges and sources**: the stock's descriptor limits (`calib-format.md` § descriptor table): PA bias 7 0-70, dBm 379 ±100, frequency 75 ±1499, voltmeter 178 0-200, RTC 382 -487..488, IQ ids -128..127, coupling 91-96 and 311-312 1-250, power 97-113 and 115-131 0-220. CW bias 153 0-70 and SWR null 143 75-125: same range as UHSDR's menu (`eeprom-import.md`). Band ids from the stock's own rows (`stock-firmware.md`): forward trims 499-509, 527-531 and SWR trims 45-55, 496-498 0-200; TX level 547-562 0-100. Not narrowed further.
- **Retries**: the two slow reads are gone (the 7 Dec read showed them doing nothing). One more read at full speed only after a short read (the chip lost mid-read): a header that fails reads the same again. `pmr171_i2c_slow` stays, always 0.
- **uimodes**: "Sends: off in this receive-only image" only under `PMR171_RX_ONLY`. TX image: FT8 ENC answers the picked line and MENU calls CQ (new `UM_A_SEND`); the glue sends through `Pmr171Ft8_Send` (the link's FT8_SEND path, TX policy applies), port -1, CQ at 1500 Hz (a default I chose), FT8 and FT4 only. Text-screen MENU says "The send line comes in a later image"; auto-call hold "Auto-call: no texts stored yet" (no auto-call texts exist). Untested on the radio.
- **Tests** (all with made-up values; each failed before: 7 and 8 compile errors against the old module and header): `test_eepromcal` `test_blank_type` (PMR-171 {6,2} imports; variants 1 and 3, Q900, unknown, other models refuse; blank byte 0 not in use and bytes 0, 12, 14, 20, 0xFE refuse) and `test_blank_out_of_range` (18 values, each refuses the whole import naming its id; typed chip only flags it); `test_uimodes` TX-image sends; new `test_uimodes_rxonly` keeps the old messages.

## Checks
- `build-uhsdr.sh firmware-pmr171` (fork `11821965`): rc 0, 42 warnings (as before, none in a changed file), flash guard 59/59, layout ok (71272 B free), EEPROM check ok (import path 43 functions, no write call), negative tests ok.
- ELF: `/home/user/Work/pmr171-open-source/build/flash/tx-enable-2-11821965.elf`.
- `make -C firmware check test` (main `9687d6c8`, fork `11821965`): ran to the end, no FAIL, error or make error line, 79 ok/pass lines; `test_eepromcal` ok, `test_uimodes` and `test_uimodes_rxonly` 225 checks each, 0 failed.
- panelsim: not run. The call budget ran out after the 20 min test run (Next).

## SWD after the flash (read only)
`pmr171_eepromcal_result` 0x24003012 (1 wanted; 0x15 out of range, 0x12 type), `pmr171_eepromcal_source` 0x24051bd2, `pmr171_eepromcal_type` 0x24051734 (16), `pmr171_eepromcal_bad_id` 0x24051724 (u16), `pmr171_eepromcal_tries` 0x24051735; `ts` at 0x24015f68: `pa_bias` +0x1b (u8), `pa_cw_bias` +0x1c (u8), `tx_power_factor` +0x38 (float, the current band), `dbm_constant` +0x244 (int32).

## Next
- Run `tools/panelsim/check.py` all scenes on main `9687d6c8` (the FT8 screen's sends changed; the glue's `ft_send` isn't in panelsim's build, so expect no change).
- The coordinator's flash and the reads above before any key-up; if 0x15, `bad_id` names the value to look at.
