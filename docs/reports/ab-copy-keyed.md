# ab-copy-keyed: holding A/B no longer stops the main loop for 3 s

Brief: `ab-copy-keyed` (19 Dec 2026), from Aram's review of #176, item 5. Branch `ab-copy-keyed`, from master 4ba3bc82.

## Change (commit 1bcffc35)
- `UiAction_CopyVfoAB` (`ui_driver.c`), under `PMR171_BOARD`: the copy is `UiAction_CopyVfoABQuiet`, and "VFO A -> VFO B" (or B -> A) goes on the message line through `UiDriver_ShowTxProtect`, which the main loop clears after 1 s (`uitime_note_due`). No `HAL_Delay`, no spectrum clear and re-init. Upstream builds (no `PMR171_BOARD`) keep UHSDR's code.
- Refused while keyed or tuning, with "A=B: not while keyed" on the message line: `UiDriver_AbCopyKeyed` tests `ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || ts.tune`, and with `PMR171_CAT` CAT's, the link's and Bluetooth's PTT and VOX's hold. That is the test `Pmr171TxRefuse_Keyed` makes on `origin/ft8-stall` (#176); when #176 merges, the body becomes `return Pmr171TxRefuse_Keyed();` (or the function goes and the call site uses it).
- Every key path goes through `UiAction_CopyVfoAB`: the F4 long press (`ui_driver.c`, the button table) and `P171_UA_COPY` (`UiDriver_Pmr171Action`, from `UK_A_COPY_AB` in `pmr171_uikeys_glue.c`). CAT already calls the quiet copy (`pmr171_cat_glue.c:534`) and is unchanged; it doesn't get the keyed refusal (cat-fill's report says 0x1B's A=B is "never in TX"; not re-checked here).
- Defaults chosen: the note's colour is the message line's red (the same call the refusals use); the success note is still skipped while the menu is open, as before; the refusal note shows in any screen, as the other refusals do.

## Tests
- Host test: none. The `firmware/` host tests don't build `ui_driver.c`. Panelsim does build it (`tools/panelsim/mainbuild.py`), but it checks drawn screens, and its `HAL_Delay` and key input would need a new scene and stubs to show the wait is gone; not written in this job's budget.
- Builds through `tools/build-uhsdr.sh` on 5374ab58 (code as 1bcffc35): `firmware-pmr171` rc=0, 36 warnings, 0 errors; `firmware-pmr171-rx` rc=0, 36 warnings, 0 errors; no warning names `ui_driver.c`. Flash guard 59 checks, 0 failed. No radio.

## Audit: waits of 10 ms or more in our firmware's sources
`git grep -n HAL_Delay uhsdr/mchf-eclipse firmware`, 158 lines; the ST HAL and USB/Ethernet driver files under `basesw/` (timeouts and init), the bootloader, the boot test and `fwprog` left out. "Keyed" is whether it can run with the radio keyed; "not traced" means not checked.

| Site | Wait | Function, reach | Keyed |
|---|---|---|---|
| ui_driver.c:1342 (before this fix) | 3000 ms | `UiAction_CopyVfoAB`, A/B hold | yes: fixed here |
| ui_driver.c:3106 | 3000 ms, 1000 in one case | `UiDriver_ShowTxErrorMessages`, from `UiDriver_TxRxUiSwitch` (the TX/RX switch), when TX isn't disabled and the PA has no power factor or no bias | yes, at a key-up, when that holds; whether it can hold on a PMR-171: not traced |
| codec.c:434 | 10 ms | `Codec_PrepareTx`, each TX/RX switch | yes, by design of the switch |
| pmr171_txcarrier_glue.c:153 | 150 ms (`TXC_WAIT_MS`), 200 FM from 28 MHz | `txc_once`, the key-up sequence (the stock's wait) | yes, inside the key-up |
| pmr171_bk4819_glue.c:23, pmr171_rfpath_glue.c:42 | as the caller asks | wait callbacks of the BK4819 and RF path code | lengths and callers not traced |
| ui_driver.c:5375 | 300 ms | `UiDriver_PowerDownCleanup` | callers at :5476, :7654, :8442 gate on RX; :7630 not traced |
| pmr171_fwupdate_glue.c:145 | 1000 ms | `fu_finish`, before the ROM's loader (no return) | not traced |
| ui_driver.c:3135 | 20 ms in a loop | `UiDriver_WaitForButtonPressed` | callers not traced |
| ui_driver.c:5774, 5840, 5871, 6826, 6836, 6844 | 20 ms loop, 5000, 5000, 10, 10, hold time | start-up functions by name (`...AtStartup`, `StartUpScreenFinish`, `WaitForBandMAndBandPorPWR`) | callers not traced |
| ui_driver.c:5923, 5952 | 500, 10 ms | `UiDriver_KeyTestScreen`, from :1045 | not traced |
| ui_driver.c:6248-6370, 6431 | 500 to 3000 ms | touchscreen calibration, `UiDriver_DoCrossCheck` | not traced |
| ui_driver.c:7098 | 3000 ms | `UiAction_SaveConfigurationToMemory` | not built: `!PMR171_BOARD` only |
| ui_lcd_hy28.c:878, 888, 2822, 2914 | 302, 300, table, as asked | LCD reset and register set-up; `Pmr171Expander_PanelReset` (expander glue :274-276, 10 and 300 ms) from `uhsdr_board.c:305` | main-loop reach not traced |
| pmr171_pll_glue.c:123, osc_si570.c:732 | 10, 40 ms | `Pmr171Pll_Init`, `Si570_Init` | init by name; not traced |
| basesw/ovi40-h7/Src/usbh_conf.c:577 | 200 ms | USB host | whether `USE_USBHOST` is set in our builds: not traced |

Keyed hits found: the A/B hold (fixed), the TX error note at the TX/RX switch (3 s or 1 s, when its PA condition holds), and the key-up's own waits (10 ms codec, 150 or 200 ms carrier). The rest is for the coordinator.

## Next
Swap `UiDriver_AbCopyKeyed` for `Pmr171TxRefuse_Keyed` when #176 merges; a panelsim scene for the A/B note if wanted; the audit's keyed hits and "not traced" rows for the coordinator.
