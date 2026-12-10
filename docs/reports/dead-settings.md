# dead-settings: the stored-only settings made to act (10 Dec 2026)

Brief: `docs/briefs/dead-settings.md`. Branch `dead-settings`, both repositories. No key-up of any kind; PTT on RTS left off.

## Items
1. **Handset volume** (HVOL, row 488): drives codec register 3 (the front handset) through `spkvol_map_hvol`: HVOL + 0x2F at the top volume step, as the stock writes it; lower steps come down with the speaker as before. Applied at once from Settings and from the link (`RXP_HVOL`). Default 64 (was 73, the stock's): 64 is the handset top spkvol measured, so a fresh store sounds as before; a store holding 73 is now 9 dB louder on the handset at the top step. Brief vs code: the stock's speaker-amp rule (amp mode 2 above HVOL 65) is not followed; `spkvol.h` records mode 2 as silent on this unit, so the amp stays in mode 1. Test: `test_spkvol` (HVOL block), `test_settings:557`.
2. **CW practice** (TRAINING, row 489): with it on, in CW, in receive, the paddles step a keyer of our own (`firmware/cwprac`; UHSDR's keyer runs only in TX) and its marks sound at the sidetone pitch (`Pmr171CwPrac_Mix`, beside the Koch sender). The paddle interrupt goes through `cwprac_paddle`, which with practice on asks for nothing; the TX check also refuses any key-up while it is on (`TXR_PRACTICE`, "TX off: CW practice", wire 60), so no path keys. Tests: `test_cwprac` (no TX request in 64 cases; UHSDR's rule otherwise; dit, dah, squeeze, modes A, B, ultimate, straight), `test_txrefuse`.
3. **dBm display** (Signal in dBm, row 359, `ts.display_dbm`): the S label shows dBm (1) or dBm per Hz (2, "-150/Hz", from `sm.dbmhz`) in the S units' place, as DBM_EN; the meter choice's volts still win. Test: `test_mainview` (`mv_meter_label`, `mv_dbm_text`).
4. **Frequency font** (row 406): ours draws the frequency in one font (`MV_F_VFO`, `pmr171_mainview_glue.c`); the row should be removed. Not done: see Next.
5. **PTT on RTS** (row 409): it already keyed through UHSDR's CAT loop (`cat_driver.c:1362`, `CatDriver_CatEnableTX`, `RadioManagement_Request_TxOn`, so every TX check, protection and refusal), with RTS as `firmware/rtsrule` keys it. Now through `rtsrule_ptt(enabled, keyed)`; off by default (`ui_configuration.c:361`). Tests: `test_rtsrule` (off never keys; RTS falling, port closed, HELLO each unkey at once). The TX lock, watt limit and SWR trip are not host-tested on this path: the fork's key-up check doesn't build on the host; each has its own suite.
6. **Apps shown** (row 551): nothing counts app use, so "used ones first" has nothing to drive; the row should be removed (also from the apps screen's menu, `UA_MENU_ROWS`). Not done: see Next.
7. **R1, R2**: see below.

## Checks
