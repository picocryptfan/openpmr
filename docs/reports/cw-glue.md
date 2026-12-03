# cw-glue: typed CW from the app on the radio's keyer (coverage row 9)

Written 3 Dec 2026 by the cw-glue job. Branch `cw-glue` in both repositories; fork commit cb47f8cd (item 1). Item 2 (the beacon) is not done: see Next.

## How TEXT_SEND reaches the keyer (item 1, fork cb47f8cd)
- `drivers/pmr171/pmr171_cwtext_glue.c` (new, full image only) holds a `cwt_sender`. TEXT_SEND target 1 checks the mode is CW and `Pmr171TxPolicy_Check` passes (else ERROR 9, TX refused, as a hand key would be), then `cwt_append` under IRQs off; a full queue or text over 256 bytes answers ERROR 7 busy. The answer is TEXT_STATE. Targets 2 and 3: ERROR 3, but their plain clear is taken; their TEXT_STATE shows room 0.
- The main loop (`Pmr171Oproto_Poll`) asks for TX with `RadioManagement_Request_TxOn` (the TX check again in SwitchTxRx). The audio interrupt (`CwGen_Process`, once a block) steps the sender only once the radio is in TX, so the send's clock starts with TX up and the first element is whole. Key down and up drive `CwGen_ProcessStraightKey` beside CAT's DTR, so shaping and break-in stay UHSDR's; the break timer is held while text is queued and runs out after the last element.
- Flags: bit 1 cancels before the text; with no text it is the stop (any link): the next block sees the key up and the falling edge starts. Bit 0 (default chosen here): text sent without it waits, queued, until a TEXT_SEND with bit 0; the web app always sets it. Speed: `ts.cw_keyer_speed`, the radio's keyer setting, clamped 5-60, taken as each send starts.
- TEXT_STATE answers TEXT_STATE_GET, and is pushed to the sending port at most every 500 ms while the queue holds text, and once when it empties.
- Caps: full image `OP_CAPS` 0x1FEE4F to 0x1FFE6F (bit 5 text to send, bit 12 the text queue); receive-only unchanged, and its TEXT_SEND and TEXT_STATE_GET still fall to ERROR 1.

## What stops it
Session end, BYE, port closed, a HELLO reset or control taken back (the owning port no longer in control); the mode leaving CW; TX dropping under it (a protection, a take-back); no TX within 1.5 s of asking (the TX check refused); `Board_PttDahLinePressed` or `Board_DitLinePressed`. Each stop is `cwt_cancel` and `CwGen_AbortSending`.

## Checks (fork cb47f8cd, main base fbb5dc2)
- firmware-pmr171: rc 0, 119 s, warnings 37, errors 0; text 1059832, data 3932, bss 556496; bank 1 846372 B used, 71132 B free. Layout ok (also run again by hand), eeprom, pins, saicheck, bool order: ok.
- firmware-pmr171-rx: rc 0, warnings 37, errors 0; text 986848; bank 1 795128 B used, 122376 B free; no `cwt_` or `Pmr171CwText` symbol in its ELF.
- The build script prints no "want" warning count; 37 was not compared with a master build, so it is not proven unchanged.
- Host: `make -s -C firmware check` clean; test_cwtext all passed; test_send_glue 55/0 failed, test_send_glue_rx 7/0 (both read OP_CAPS).

## On the radio (owner, dummy load, their OK for each key-up)
1. CW mode, the web app's CW panel: send "VVV TEST"; it keys at the keyer speed with clean edges; TEXT_STATE counts down to 0.
2. During a long send: the app's cancel (clear, no text) ends it within a dit; CONTROL 0, closing the tab and the radio's take-back each end it.
3. Change mode to USB mid-send: keying stops. TX lock on, or a frequency outside the TX range: ERROR 9, no key-up.
- Found: on the PMR-171, `Board_PttDahLinePressed` and `Board_DitLinePressed` return false (PE0 and PE1 aren't key lines), so "the radio's own PTT or key stops it" only takes effect once the radio's PTT and key inputs are read through them, or through a hook the glue can call. The owner should know this before testing.

## Next
- Item 2, QRSS and DFCW beacon (coverage row 11), not started: the rows under MENU_CW in `ui_menu_structure.c`, `ui_menu_internal.h` and `ui_menu.c`, beacon mode (off, QRSS, DFCW) and dot length (1-120 s) as `EEPROM_PMR171_CW_BEACON*` at 662-663 (bump `EEPROM_FIRST_UNUSED`, add `ui_configuration.c` rows), a Start/Stop row that isn't stored (a stored "on" would key up at boot), the station call (`Pmr171Ft8_StationText`) as the text. The beacon goes through the same sender, with no owning port (-1), so the `cwt_cfg` mode and dot length are set when it starts. DFCW's dash tone needs a few Hz of offset on the CW DDS (`softdds_configRunIQ` in `cw_gen.c`) at each tone edge. The protocol has no beacon target (TEXT_SEND targets 1-3), so the app can't start it without a protocol change.
- The Koch sender on the radio (coverage row 8); the USB keyboard into `cwt_append`.

## cw-glue-2 (3 Dec 2026, branch `cw-glue-2` in both repositories)
- Items 1 and 2 committed (fork 2b7231a3, beacon next commit); item 1 builds: both rc 0, warnings 37 (master 37). Next: the Koch sender.
