# keys-fix: keys the owner found wrong at the 21 Dec sitting

Branch `keys-fix` from master `2d58af90`. Brief `keys-fix` (four items), then brief `ptt-key` (part 2: items 2 and 4, the pull request). No radio used.

## 1. A long `.` press keys TX: fixed in 11e9dc4f (job dot-carrier)
- The owner said yes (21 Dec 2026, about 02:20 UTC) to stopping it; TUNE gives a carrier.
- Path: code 29 is `.` (`firmware/keys/keys_map.c:18`), mapped to `UK_DOT` (`firmware/uikeys/uikeys.c:238`). Its long action was `UK_A_CARRIER` with the transmit flag set (`uikeys.c:33`), and the glue started UHSDR's tune carrier (`pmr171_uikeys_glue.c`, `carrier()`).
- Change: `[UK_DOT]`'s long action is now `NONE`, its transmit flag 0 (the short press, DMR settings, is kept; the key map gave the hold nothing else). The glue's `carrier()`, its `case UK_A_CARRIER` and the carrier's stops in `tx_watch` are gone (`tx_watch` keeps the FT8 stop). `uk_carrier_start`/`uk_carrier_tick` in `uikeys.c` and the enum value `UK_A_CARRIER` stay, with no firmware caller now; `test_carrier` still covers the ticker. Removing them is left to review.
- Tests: new `test_dot_hold_no_tx` (both screens, every `uk_mode`, with nothing, the Modes list, a panel or an entry open first: a held `.` gives no transmit flag). Built against the old `uikeys.c` it failed 80 times at that check (83 failures in all); on 11e9dc4f 0. Two older checks asserted the carrier and were changed to the owner's new rule: `test_entry` (a held `.` after an entry: no TX, action none) and the transmit-flag loop in `test_route` (only NUM and TUNE holds send).
- `docs/keys-plan.md`: the `.` row says the hold sends nothing (d883761d). No key-list text in the firmware names the carrier.

## 2. The front panel PTT does nothing: fixed in 3b0a1853
- Cause: code 30, the matrix pair PD13 driven, PH6 read (`keys_map.c:17`, named "?"), had no case in `uk_key_of_code` (`uikeys.c:215-246`) and no other reader, so the key did nothing.
- Stock (high, from the local SWD backup): its main-screen key table (`0x080e8968`) gives code 30 a handler that sets the PTT source byte the mic PTT sets and raises the mic PTT's TX request (`0x080460e0`); a second press unkeys. The stock toggles; ours keys while held and unkeys on release, as the mic PTT does (the brief).
- Fix: `KEY_PTT = 30` (`keys.h`), named "PTT" (likely) in `keys_map.c`. `Pmr171Keys_Scan` takes code 30 from the radio's own matrix scan only, before the hand mic's, link's and SWD keys are added, and takes it out of the bits the key map sees (and out of the link's and the SWD key's), so it never reaches a key map action and no link or scripted key keys TX. Each scan hands its level to `Pmr171PttPin_Panel` (`pmr171_pttpin_glue.c`).
- The press runs the mic PTT's own actions: `Pmr171PttPin_Exti`'s body is now `press(line, held)`, called by the mic's EXTI edge and by the panel key's debounced press with `PTTPIN_LINE_PTT`, so the same `pttpin_edge` row (RX-only refuses, CW-type modes start the keyer's dah) and the same `RadioManagement_Request_TxOnLine`. The TX checks are at the switch for every source: TX disabled at `radio_management.c:1474`, TX lock, TX range and the protections at `:1498-1503` (`Pmr171TxPolicy_KeyUp`, `Pmr171TxProtect_KeyUp`).
- The release: `Pmr171PttPin_Held(PTTPIN_LINE_PTT)` is now the mic pin or the panel key held, so `Board_PttDahLinePressed` (`uhsdr_board.c:887`) and the release poll (`radio_management.c:2261`, `pttpin_release`, SysTick) unkey on the panel key's release as for the mic, and every other reader of "PTT held" (tuner, SWR sweep, TX protect, CW keyer) sees it as the mic PTT.
- Before Init (`uhsdr_main.c:521`), as for the mic's lines, the panel key does nothing, so the start-up screen's "any key" scans can't key TX.
- Defaults chosen: debounce 20 ms (as `keys_default_timing`); `PTTPIN_PANEL_STALE_MS` 300 ms. The key is read by the main loop's scan (every 10 ms, `ui_driver.c:8420`, not gated by TX), not a pin: if scans stop while it is held, it reads released after 300 ms and TX ends by the release path; a key still down when scans come back gives no new press. The 300 ms is a choice, not a measured loop time.
- Logic in `firmware/pttpin` (`pttpin_panel_step`, `pttpin_panel_held`), host-tested in `test_pttpin.c`: debounce and press, one press per hold, 3 s held keeps TX, release ends TX within the hold, a 10 ms bounce gives nothing, the stale time, no new press after it, the ms clock's wrap. The TX lock and trip refusals are the switch's, shared by every source and not covered by a host test of this path.

## 3. A short Power press does nothing: fixed in 7d667f10
- Cause: PC8, the Power key (`docs/reports/rx-power-run.md` row 8), was never fed to the key scan: `km_direct` returned 0 for input 0 (`pmr171_keys_glue.c:74-82` before the fix).
- Fix: the power glue keeps the key's level for the scan, `Pmr171Power_KeyDown()`, 0 until PC8 is set up and until the press that powered the radio on is released, so a power-on never gives a short; short Power gives "next meter" (`uikeys.c:34`, `docs/keys-plan.md`). A long Power press (`UK_A_POWER_OFF`) now does nothing in the glue; the power glue still switches off at 3 s. No host test: all glue.

## 4. Switching to CW moves the dial to 7.030 MHz: one firmware path found, not changed
- No firmware source sets 7.030 MHz (`git grep 7030000`: host tests, panelsim, and the CAT trial rows `tools/rx-trial-rows*.txt`, `cw-40m --hz 7030000`).
- The mode key's apply moves the dial only for `um_dial_digital` modes (`pmr171_modekey_glue.c:172-218`, `uimodes.c:455`); CW is not one. Band memory is not used on a mode switch.
- The FT8 tile does move it: `ft8_open` (`pmr171_uiapps_glue.c:2499-2513`) saves the dial before it and goes to the band's FT8 dial; `ft8_back` (`:2526-2545`, polled at `:2756`) ends it when the mode changes, and `ua_ft8_end` (`firmware/uiapps/uiapps.c:939-940`) puts the old dial back when the FT8 dial wasn't tuned. So: dial at 7.030 (the runner's CAT rows), FT8 tile (7.074), then CW from the Modes list or the mode key: the dial goes back to 7.030. That is a dial move on a switch to CW.
- Not changed: it is the designed behaviour, asserted by `test_uiapps.c:665` ("a mode picked stays, the dial goes back", with CW), and whether the owner had opened the FT8 tile is not known. If the owner's rule covers it, the change is in `ua_ft8_end` (no dial back on a mode change, only on MENU) with that assertion changed: the owner's call, through the coordinator.
- What settles it on the radio: set 7.030 MHz, open the FT8 tile, then pick CW: the dial reads 7.030 if this is the path. Then from 7.074 USB without the tile, pick CW: it should stay at 7.074.

## 5. Round 2 (Aram's review, 22 Dec 2026): a panel PTT held at power-on keyed TX: fixed in 8216aa86
- Cause: `pttpin_panel_t` started released with no seen-released gate, so a key held or stuck at power-on gave a press after the 20 ms debounce, on the first scans.
- Fix: `seen_up` in `pttpin_panel_t`. A press counts only once scans have seen the key released for the debounce time since `pttpin_panel_init` (the glue's zeroed static is the same state) and since the last gap of 300 ms (`PTTPIN_PANEL_STALE_MS`) or more between scans. A key down without it gives neither a press nor a held level, so no "PTT held" reader (the release poll, the CW straight key in `cw_gen.c:699`, the tuner and sweep glues) sees it either.
- How the mic PTT does it: its pin is an EXTI on the falling edge (`pmr171_pttpin_glue.c:32`, `GPIO_MODE_IT_FALLING`), so a press held from power-on gives no edge and keys nothing until let go and pressed again. Its held level is read live and has no gate: not changed here. The CAT TX is a command, not a level. The Power key already has its own gate (`seen_released`, `firmware/power`).
- The matrix is read straight from GPIO (`km_read`), with no failure return; the one time its state is not known is a gap in the scans, which the gate covers.
- Not checked: whether the key map's own keys (TUNE, from before #213) act on a key held at power-on.
- Test: `test_pttpin` round 2 cases (held from power-on for 1000 scans, a bounce while held, let go then pressed, down after a gap, the gap at and just under 300 ms, held through a gap then let go and pressed). The same test on 5104b2c1's `pttpin.c`: 1309 failed. The earlier panel cases now start with the key seen released; their assertions are unchanged.

## Tests and build
- Round 2, on 8216aa86: `test_pttpin` all passed; `test_keys` 0 failures; `test_keyscreen` 33 checks, 0 failed; `test_uikeys` 11270 checks, 0 failed; `test_uikeys_rxonly` 11270, 0 failed. Build `tools/build-uhsdr.sh firmware-pmr171` on 8216aa86: rc=0, 0 errors, 36 warnings, flash guard 59 checks 0 failed, layout, legacy, eeprom, nor, pins and saicheck ok; its last line: bool order check: 202 PMR-171 files, 0 failing.
- Host, on 3b0a1853: `test_pttpin` all passed; `test_keys` 0 failures; `test_keyscreen` 33 checks, 0 failed. No full suite (merge-check queue).
- Build `tools/build-uhsdr.sh firmware-pmr171` on 7d667f10: rc=0, 0 errors, 36 warnings, checks ok. On 3b0a1853: rc=0, 0 errors, 36 warnings, layout, saicheck and the negative tests ok; its last line: bool order check: 202 PMR-171 files, 0 failing

- dot-carrier, on 11e9dc4f: `test_uikeys` 11270 checks, 0 failed; `test_uikeys_rxonly` 11270, 0 failed. build firmware-pmr171 on 11e9dc4f: owed (waited on the build lock behind a merge check from 06:49 UTC, stopped at 07:04 UTC; group 2818405 confirmed stopped)

## Next
1. Item 1: done (11e9dc4f); a device check that a held `.` no longer keys (a hold is pressed, so the owner there in case it did).
2. Item 4: the owner's word on the FT8 tile's dial restore, or the radio reading above.
3. Device check of item 2 (needs the owner there: it keys TX): a press keys and the release unkeys, at the lowest power, with TX lock on (refused) and off.
