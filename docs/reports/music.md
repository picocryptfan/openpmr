# music: the MUSIC app

Job `music`, branch `music` in both repositories (main from 0fa587c6, fork from eea147a2). Brief `docs/briefs/music.md`.

## Built
- `firmware/musicapp/musicapp.c`: keys (`mu_key` :7, press on/off, knob or LEFT/RIGHT volume), volume per family (`mu_vol_arg` :24), the end (`mu_end` :37), rows (`mu_rows` :54). uiapps: MUSIC tile opens `UA_V_MUSIC` (`uiapps.c` MUSIC row, `mu_key_ua`, `b_mu`).
- Fork `pmr171_fm_glue.c` `Pmr171Music_End`: ends through the route owner (`Pmr171Audio_Music(0)`, which now returns -1 while the close is owed); a PTT press since MUSIC opened (`Pmr171Ptt_Presses`, counted in the interrupt) makes the cause PTT, and `Pmr171Fm_Poll` ends it on a press that asked no TX (TX lock, the receive image). Expander writes stay in the main loop: `Pmr171Ptt_Press` runs in the EXTI interrupt, so it is not called from there.
- Fork `radio_management.c` `RadioManagement_FmRefuse`: MUSIC ends first, before FM's hand-over and every TX check, on tune, `SwitchTxRx` and `Request_TxOn`; the receive image's `Request_TxOn` ends it too. A route that won't come out refuses the request as `TXR_SWITCH_FAILED` (an expander write failed; no new reason added).
- Fork `pmr171_uiapps_glue.c`: the MUSIC screen (`draw_mu`, rows twice a second), on when opened as the stock's, not in TX (`MU_E_TX`); leaving by any way ends it (`mu_leave`, as `fm_leave`); the press's off is the owner's and shows no end. `Pmr171Bt_Link` added to the bt glue.
- Settings: no new row. The MUSIC volume row exists: id 494 "Bluetooth music" (0-15, `EEPROM_PMR171_BT_MUSIC_VOL`); the knob changes it, the bt glue's poll sends it. Brief said ids from 816; the code already has it.

## The module's commands (btmod.c, from bt-modes.md)
- Volume: family A `AT+CA` 0-30 (setting x 2; the stock's set-up sends `AT+CA30`), family B `AT+VOLUME` 0-15 (the stock's `AT+VOLUME5`, `AT+VOLUME15`). Both known, so neither is left at a fixed value; with no module the row shows "-".
- Play/pause, next/previous: not in the stock's code (bt-modes.md, uart-trace), so left out. The close's stop (`AT+CB` A, `AT+DISC` B) is btmod's existing guess from public command sets, not yet seen on the device.

## Tests
- `test_musicapp` (new): keys, volume per family through btmod (`AT+VOLUME9`, `AT+CA12`), route on and off (expander 0 bits 8/14, 2 bits 11-12), the end on each cause (leave, PTT, TX) with the route's writes all before the key-up's, `AT+DISC` sent, a stuck route refused then retried, rows. `test_uiapps`: MUSIC opens its view, press and knob.
- Failing with code taken out: `mu_end`'s close call (17 fails), family A's x 2 (1), the press's toggle case (1). The glue's wiring has no host test.
