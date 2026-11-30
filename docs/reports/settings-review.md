# settings-review: key and TX-setting paths of settings-link

Read only: here `8fc7b99` (settings-link merge), fork `540c88b0`. No build, no device. Severities: **block** (blocks a flash of an image with it), **fix** (fix before release), **note**. Fork paths are under `mchf-eclipse/drivers/`; "glue" is `pmr171/pmr171_oproto_glue.c`, "menu glue" `pmr171/pmr171_menu_glue.c`.

## 1. Keys: can a link key start TX past control or the TX check? No. Does a dropped link let go at once? Yes.
- KEY, SET_STEP and SET_VALUE need control (`firmware/oproto/oproto.c:565-570`); keys are let go when control ends (glue:725), on HELLO and on a closed link (`link_keys_off`), and after 5 s.
- Only six keys reach UHSDR buttons: MENU F1, BAND BNDP, MODE G1, BW G4, LEFT STEPM, RIGHT STEPP (`pmr171/pmr171_keys_glue.c:91-98`); no TUNE (F5), no PTT. Their press and long press in the normal set are menu or save, mode, filter, step and band (`ui/ui_driver.c:7035-7050`). The link's turn drives only the dial (`ui/encoder/ui_rotary.c:189`); menu selection and value change are encoders two and three (`ui_driver.c:3594, 3882`), so keys can't step the radio's own menu around the SET rules.
- **note** With keyer mode on (M1 long, unmapped: `ui_driver.c:7044`), MENU from the link plays keyer memory 1 (`ui_driver.c:7063`), which calls `RadioManagement_Request_TxOn` (6638) and keys through the switch's check (`ui/radio_management.c:1086-1088`). That TX is the UI's own, not the link's PTT, so it isn't cleared when the link's control ends (protocol.md §5.4 says the link's text queue is).
- **fix** The operator's LEFT can't take control back while the link holds any key: `keys_step` tracks one key at a time (`firmware/keys/keys.c:55-63`), and `Pmr171Oproto_Key` drops LEFT and RIGHT whenever the link's key isn't physically down (glue:349). A client that re-sends HOLD inside 5 s keeps the whole panel dead, LEFT included. The radio's PTT still ends a link's TX (glue:711-713), and closing the port ends control.
- **fix** The reverse also fails: a short press is reported on release (`keys.c:72-76`), after the glue let go at debounce + 100 ms, so glue:349 sees no link key and takes the link's own LEFT press as the operator's, which takes control back from the link. This fails safe, but contradicts `docs/protocol.md` line 85. Fix both by tagging the event with its source when the scan starts it, not by testing `lk_code` when it ends. Device run step 3 would show it.

## 2. TX settings: does each need control, and can one be changed past the TX check? Each needs control; three gaps.
- The list is TX Lock, TX Range, Region, TOT, mic and line, ALC, compression, PA bias, IQ TX balances, coupling, SWR threshold, tune power and tone, CAT PTT RTS, TX filters and power reductions (menu glue:22-40), plus the whole PA Configuration group (menu glue:120). They get ERROR 7 while UHSDR is in TX or the link's PTT is on (glue:406-409, `firmware/menuwalk/menuwalk.c:76-77`). TX Range and Region go through `Pmr171TxPolicy_SetTxRange` and `_SetRegion` (`ui/menu/ui_menu.c:2567-2590`), so the check sees them.
- **fix** The SWR threshold steps down to 1 (`ui_menu.c:2944-2947`), and 1 turns the SWR trip off (`firmware/txprotect/txprotect.h:23`, `txprotect.c:112, 121`). A link in control can switch the trip off while in RX, as the panel menu can. The owner's rule says the SWR trip holds. The owner should decide whether the link may set 1.
- **fix** These items are not in `tx_ids`, so they change during TX: `CONFIG_FREQUENCY_CALIBRATE` (`ui_menu.c:2853`) moves the real TX frequency away from `tune_new`, which is what the check tested (`radio_management.c:1086`); `CONFIG_PMR171_RFPATH_MODEL` changes the filter wiring (`pmr171/pmr171_rfpath_glue.c:31-36`; whether that touches TX relays wasn't confirmed). CW keyer, FM tone and digital-mode items weren't swept.
- **note** `tx_busy` doesn't count TX that has been asked for but not started (a pending `Request_TxOn`) or TX from another source not yet switched. The window is short.

## 3. Reads: can a listing or a value read run a side effect? No save, reset or calibration step; one small effect.
- MENU_READ and SET_GET need no control. They draw each item in render mode with `var` 0 (menu glue:89-123), and every "press DEFLT" action runs only in set-default mode, which the link never uses (`ui_menu.c:2436-2490`).
- **note** The step helpers clamp an out-of-range value in render mode too and report a change (`ui_menu.c:194-199`), so a read of a corrupt stored value runs that item's change handler, for example `Rtc_SetPpm` (`ui_menu.c:3925-3932`). The radio's own menu does the same when it draws the item. The walk also draws hidden items (RTC reads with no VBAT).

## 4. Writes: can the link write sectors 0, 14 or 15, the serial EEPROM, or reset the config store? No. Is the refused list complete? No.
- The serial EEPROM resets are "n/a" on the PMR-171 (`ui_menu.c` `#ifdef PMR171_BOARD` before `case CONFIG_RESET_SER_EEPROM`), and Restore skips `ConfigStorage_CopyFlash2Serial` (`ui_menu.c:2476`); both are refused as kind 5 (menu glue:44-47) and need set-default mode anyway.
- **fix** These are missing from `action_ids`: `CONFIG_RTC_START` (`ui_menu.c:3938-3946`: one step starts the RTC and reboots, listed when `ts.vbat_present`, `ui/menu/ui_menu_structure.c:168`), and `MENU_DEBUG_CLONEOUT` and `MENU_DEBUG_CLONEIN` (`ui_menu.c:4266-4285`, always listed: `ui_menu_structure.c:444-445`), which start CAT clone transfers. I couldn't find `CatDriver_CloneInStart`'s body, so what clone-in writes is unknown.
- **note** A MENU hold from the link runs `UiAction_SaveConfigurationToMemory` (`ui_driver.c:7035`), the same config store the power-off save writes. Its sectors are what the build's layout check covers (settings-link report, Checks).

## 5. 0x54: does a region change alter TX with Regional off? No. Can it leave a state the menu can't show? No.
- The region is read only by the Regional step (`firmware/txpolicy/txpolicy.c:114-118`). 0x54 sets only 0-3 and skips a set equal to the current reading (`pmr171/pmr171_cat_glue.c:573-584`), so a stored Canada or US region survives a "2". Clearing the region while Regional is on is refused (`txpolicy.c:44`). Every result is a menu value. Other uses of `pmr171_region` outside txpolicy were not swept.
- **note** CAT has no control step. It refuses only during TX, not while TX is asked for. CAT can already key PTT, so it reaches nothing new.

## 6. Load: can a flood stall the main loop? Yes, from a client in control.
- **fix** Each poll drains the whole 2048-byte ring (glue:28, 685). Each SET_VALUE runs up to 1000 steps of two handler calls each (`menuwalk.h:20`, menu glue:220-226), and non-TX items are allowed during TX. The SWR trip, TX timer and watchdogs tick in the main loop (`ui_driver.c:7440`), so a burst of SET_VALUEs delays them. This is my estimate, not measured: tens of ms to seconds. Fix: a time budget per poll, or a cap on SET steps while TX is on.
- Pushes are four render calls every 10 ms, and only when 512 B are free (menu glue:237-257). MENU_READ stops when the CDC buffer is short (glue `menu_send`). Sends never block (glue:626). These are small.

## 7. Receive-only image: are link keys and settings still refused for TX? Yes.
- The gates are the same, and the TX switch and tune refuse under `PMR171_RX_ONLY` (`radio_management.c:543-544, 1013-1016`), so a keyer play from a link key ends at the refusal. I didn't read the context of lines 1536 and 1576.

## Verdict
Nothing here blocks a bench flash of an image with settings-link. Six fixes before release: LEFT take-back (both directions), SWR off from the link, the missing TX items, the missing actions and the load cap.
