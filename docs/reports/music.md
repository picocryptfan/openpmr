# music: the MUSIC app

Job `music`, branch `music` in both repositories (main from 0fa587c6, fork from eea147a2). Brief `docs/briefs/music.md`. Code: main a49f8a67, fork 4c7d9129.

## Built
- `firmware/musicapp/musicapp.c`: keys `mu_key` :7 (press on/off, knob or LEFT/RIGHT volume), `mu_vol_arg` :24 (per family), `mu_end` :37, `mu_rows` :54. `uiapps.c`: the MUSIC tile opens `UA_V_MUSIC` (`mu_key_ua`, `b_mu`).
- Fork `pmr171_fm_glue.c` `Pmr171Music_End`: ends through the route owner (`Pmr171Audio_Music(0)` now returns -1 while the close is owed). A PTT press since MUSIC opened (`Pmr171Ptt_Presses`) makes the cause PTT; `Pmr171Fm_Poll` ends it on a press that asked no TX. `Pmr171Ptt_Press` runs in the EXTI interrupt, so no expander write is made there.
- Fork `radio_management.c` `RadioManagement_FmRefuse`: MUSIC ends first, before FM's hand-over and every TX check (tune, `SwitchTxRx`, `Request_TxOn`; the receive image's `Request_TxOn` too). Its writes finish before the TX switch's first. A route that won't come out refuses the request as `TXR_SWITCH_FAILED` (an expander write failed; no new reason added).
- Fork `pmr171_uiapps_glue.c`: the screen (`draw_mu`, refreshed twice a second); on when opened, as the stock's; not in TX (`MU_E_TX`); leaving by any way ends it (`mu_leave`). `Pmr171Bt_Link` added to the bt glue.
- Settings: brief and code differ: the MUSIC volume row already exists, id 494 "Bluetooth music" (0-15). No new row; the knob changes it.

## The module's commands (`btmod.c`, from `bt-modes.md`)
- Volume: family A `AT+CA` 0-30 (setting x 2; the stock sends `AT+CA30`), family B `AT+VOLUME` 0-15 (the stock's `AT+VOLUME5`/`15`). Both are known, so neither is left at a fixed value.
- Play/pause, next/previous: no command for them in the stock's code, so left out. The close's stop (`AT+CB` A, `AT+DISC` B) is btmod's guess from public command sets, not yet seen on the device.

## Tests
- `test_musicapp` (new): keys, volume per family through btmod, route on and off, the end on each cause (leave, PTT, TX) with route writes before the key-up's, `AT+DISC` sent, a stuck route refused then retried, rows. `test_uiapps`: MUSIC opens its view, press and knob.
- Failing with code taken out: `mu_end`'s close call (17 fails), family A's x 2 (1), the press's toggle case (1). The glue's wiring has no host test.

## Checks (main a49f8a67, fork 4c7d9129)
- `firmware-pmr171` rc 0, warnings 36, layout ok, pins ok, bank 1 free 79,576 B (floor 65,536). `-rx` rc 0, warnings 36, layout and pins ok, bank 1 free 145,364 B. ELF `/home/user/Work/pmr171-open-source/build/flash/music-4c7d9129.elf` (9,455,440 B).
- panelsim rc 1: the main build fails to link only on the 8 A-CALL glue functions (as the brief said); host build 0 warnings, 0 new fork warnings. The `music` scene is added but not run.
- `node --test web/test/`: 265 tests, 265 pass. `make check test`: rc 0, no failures (`test_musicapp` ok, `test_uiapps` 58,992 checks, 0 failed); `test_txswitch` passed.

## Next
- Run panelsim's `music` scene once `acall-2`'s glue is merged. On the device: MUSIC open, then PTT; read the expander words and confirm the phone stops on `AT+DISC`/`AT+CB`.
