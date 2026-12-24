# screen-audit: what each mode's screen shows in receive and transmit (21 Dec 2026)

Branch `screen-audit`, cut from master 1a07c9af. Report only: no firmware changed, no radio, panelsim not run (call budget), so every cell is from the code. Paths: `G` = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_mainview_glue.c`, `UM` = `.../pmr171/pmr171_uimodes_glue.c`, `UI` = `uhsdr/mchf-eclipse/drivers/ui/ui_driver.c`.

## Which screen a mode gets
`mode_now` (UM 99-108) and `um_home_of` (`firmware/uimodes/uimodes.c` 10-17): CW, RTTY and PSK get the text screen (`draw_dec`, UM 279); USB with FT8/FT4 decoding on gets the FT8 screen (JS8 and WSPR draw their own on it); FreeDV gets its own (`draw_fdv`); USB, LSB, AM, FM and the other digital modes keep the main view. A mode screen calls `Pmr171MainView_Hide(true)` (UM 531), and every main view draw then returns at once (G 250, 275, 364, 410, 446, 459).

## The table (RX = receive; TX = keyed; after = just after unkey)
| Item | Main view RX / TX / after | Text screen (CW, RTTY, PSK) | FT8/FT4 screen | JS8 | WSPR | FreeDV |
|---|---|---|---|---|---|---|
| Mode | yes / yes / yes (G 304) | yes (UM 218) | yes (`ft_strip`) | not known | not known | yes (`fdv_strip`) |
| Frequency | yes / yes / yes (layout G 123-125, drawn by UHSDR) | yes (`dec_freq`) | yes (`ft_strip`) | not known | not known | yes (`dec_freq`, UM 722) |
| S-meter | bar and S label / no / yes (G 456-468; `MeterMode` UI 3308, 3351) | S label only, no bar (`dec_sm`); TX: not known what it reads | no | not known | not known | S label (`dec_sm`) |
| TX meter (watts) | no / bar only, no number (G 369-383, 444-453; UI 5310) / no | no | no | no | no | no |
| S label in TX | stays at the last receive value (G 459 returns in TX) | as left | - | - | - | - |
| Power setting | yes / yes / yes, step or level text (G 324-327) | no | no | no | no | no |
| SWR | no / no (none in G; UI 5315-5317 keeps it for CAT only) / no | no | no | no | no | no |
| TX sign | no / red "TX" (G 299-301) / gone at `MeterMode(false)` refresh (G 437-441) | no | no: strip says "RX" always, line "TX even: off" (`ft_tx`, UM 494-500) though `ft_send` keys | yes, red or amber "TX" (`pmr171_js8_ui.c` 129-135) | receive only (`pmr171_wspr_ui.c` 3) | yes, red "TX" (`fdv_strip`) and "TX ... mic" |
| Supply volts | yes / yes / yes (`strip_right`, G 220-227) | no | no | no | no | no |
| Tune (ATU) T | yes when the icon is not off (G 228-238) | no | no | no | no | no |
| PA temperature | no (read only by meters and TX protection, UI 8337-8341) | no | no | no | no | no |
| Filter width | yes (G 316) | yes (`dec_strip`) | no | not known | not known | no |
| Step | yes (G 351-354) | no | no | no | no | no |
| Clock | yes while the RTC runs (G 211-218) | yes (`strip_clock`, UM 146) | yes | yes | not known | yes |

"no" in the mode screens: the item is not among what their strip and draw functions write (`dec_strip`, `fdv_strip`, `ft_strip`, JS8 `strip`); no call to `Pmr171MainView_VoltsText` or `Pmr171Tuner_Icon` in `UM`, `pmr171_js8_ui.c` or `pmr171_wspr_ui.c`. "not known": that screen's draw code was not read.

## Why the CW screen hides them
CW's home is the text screen (uimodes.c 14). `Pmr171UiModes_Poll` opens it whenever the home is free (UM 683-684; free = no menu, no panel, no entry, main view active, no apps screen: `pmr171_uikeys_glue.c` 1062), and `open_screen` hides the main view (UM 531). Its strip `dec_strip` (UM 200-222) draws VFO, mode, width, "AFC off", NR/NB and the clock; `dec_sm` only an S label. Volts, the T, the TX sign and the TX meter exist only in the main view's strip and meter, which draw nothing while hidden. With a menu up the home is not free and `Pmr171UiModes_Cover` closes the screen (UM 543-546), so the main view's strip shows: that is why the T and volts appear with PA open (which callers call `Cover` was not traced).

Smallest fix (not made): give the mode screens' strips the main view's right side. Export `strip_right`'s parts (or a `Pmr171MainView_StripRight(x_end, y)` helper) and call it from `dec_strip`, `fdv_strip`, `ft_strip` and JS8's `strip`, with volts, the T icon and `ts.txrx_mode` added to each strip's change signature (`sig`), plus a red "TX" first while keyed. In TX, `dec_sm` would show the watts and SWR text (`mv_tx_text` from #200) in place of the S label. `ft_strip`'s fixed "RX" and `ft_tx`'s "off" would follow the real keyed state. Poll already ticks these every 100 ms (UM 717-735).

## Pull request #200 (Aram's, not touched)
Files: `firmware/mainview/*`, `G`, its header, `UI`, panelsim, tests. It adds "16.2 W SWR 1.3" at the VFO line's right on the main view while keyed (replacing the frozen S label). Once merged it covers: the main view's watts number and SWR in TX, and the stale S label. It does not touch `UM`, `pmr171_js8_ui.c` or FreeDV, so still open after it: every item above for CW, RTTY, PSK, FT8/FT4, JS8 and FreeDV (TX sign on FT8, watts, SWR, volts, T on all of them); PA temperature on every screen; the main view's watts stay a bar plus #200's text.

## TUNE in CW: "NO TX: AUDIO CLOCK"
What the code says. The clock the protection reads is `ts.sysclock` (`pmr171_txprotect_glue.c` 173). It advances only in `UiDriver_Callback_AudioISR` (UI 8094-8100), which `AudioDriver_I2SCallback` calls at its end in receive and transmit alike (`drivers/audio/audio_driver.c` 3065). `txpr_tick` counts `clock_still_ms` keyed or not (`firmware/txprotect/txprotect.c` 115-121), with `dt` from SysTick (glue 144); keyed, 100 ms still trips `TXPR_NO_CLOCK` (156); a key request is refused with it (262). So the trip means the I2S DMA interrupt (or that count) stopped for 100 ms or more.
What was ruled out: no `HAL_I2S_DMAStop`, SAI stop or other DMA stop call outside the HAL sources; no interrupt masking (`__disable_irq`, BASEPRI, NVIC disable) in the txcarrier, tuner, bk4819, txswitch, txprotect or meters glue; `RadioManagement_Tune` (`radio_management.c` 762-818) only sets the tune power and calls the TX switch; `TxProcessor_Run` in CW calls `TxProcessor_CW` (`tx_processor.c` 1027-1030).
Cause: not known from the code read here. What would settle it: a read-only SWD read of `ts.sysclock` and the I2S DMA stream's enable bit and NDTR, in CW receive, then with TUNE held, then the same in USB. If the clock already stalls before key-up, the "at once" trip is the refusal at line 262; if it stops at the switch, the TX switch path (`RadioManagement_SwitchTxRx`, codec TX/RX switch) is next to read.
Smallest fix: none proposed until the cause is known; widening `TXPR_CLOCK_STALL_MS` or skipping the check in CW would hide a real stalled-audio fault.
Pull request #130 (open): its audio_driver change picks the CW gain pair, its codec change writes the right line-out register (`Pmr171TxCarrier_LineOutReg`), its tx_processor change is CW at zero IF; none of these lines stops I2S or touches `sysclock`. Image S (`sitting-21dec`, 81b4d3d2): its delta from master changes no audio driver, codec or TX processor file, and no `clock` line in txprotect or its glue (its changes there are the tune's SWR limits); it changes `pmr171_tuner_glue.c` by 306 lines, not read for this. So on the clock path S is the same as master; whether S trips the same is the same open question.

## Next
1. SWD read above (receive-only reads, no key-up needed for the first two steps; TUNE held needs the owner's OK as a key-up).
2. The strip fix above, after #200 merges, so it can reuse `mv_tx_text`.
3. Panelsim renders of the CW, FT8 and FreeDV screens, keyed and not, to confirm the table's "no" cells.

## Since then (22 Dec 2026)
Checked in batch 4 (b91f7189c), 22 Dec. This report is as written on 21 Dec; read it with these notes.
- #200 merged on 21 Dec, so "Next" step 2 can go ahead; the strip fix is open as #211 (mode screens: volts, T and TX in the strip; PA hot note; redraw after a note).
- "NO TX: AUDIO CLOCK" ("Cause: not known" above): traced and fixed by #208 (tune-fix), which is in batch 4: `docs/reports/tune-fix.md` section 1. Its cause: the tune's key-up holds the main loop about 150 ms inside the tick, so the clock check paired an early time with a later clock read. That is read in code and host-tested, not yet confirmed on the radio. The SWD read proposed above is therefore not needed first; #208 is still open.
