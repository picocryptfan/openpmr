# settings-g7-10: groups 7 and 10 into the table

Branch `settings-g7-10` in both repositories (base main 560f1bde, fork 811c603f). Final code: main 4874cd63, fork 1fd5230f.

- Group 7, main 7fef91fc, fork 3602316e: GPS 541, GPS sets the clock 542, grid from GPS 543, APRS beacon 544 (0 "off", min), SSID 545, path 546, symbol 547, KISS TNC 548. Value alone, as UHSDR's cases.
- Group 10, main 4874cd63, fork 1fd5230f: crypt 619, key slot 620 (1-4, the number only, no key), receive 621, own id 622, target id 623 (0 "all"), hop 624, set 625, start 626 and end 628 (row in kHz, stored in Hz as before; knob step the hop step via `st_hop_step_khz`, weak 25 in settings.c), step 630, first 631, last 632, rate 633 (the stored rate; steps and snaps to 1 2 4 5 8 10 20 25 40 50, `st_hop_rate`), pattern 634, time 635, hold 636. Key slot and hop rows: on a change alone, `Pmr171Crypt_KeysChanged` (slot) then `Pmr171Hop_Changed`; a hop the glue refuses returns its `Pmr171Hop_Note` and stays off. Crypt on, receive and ids: value alone.
- No TX flag on any of the 24 (none was in the link's `tx_ids`; UHSDR's cases refused nothing in TX). Defaults chosen: the row labels and help texts, kHz for hop start and end.
- Cases and menu entries out: all 24 (CONFIG_PMR171_GPS, _GPS_CLOCK, _GPS_GRID, _APRS_INT/_SSID/_PATH/_SYM, _KISS_TNC, _CRYPT, _CRYPT_KEY, _CRYPT_RX, _OWN_ID, _TARGET_ID, _HOP and its 11). Kept: GPS_STATE, SAT_TRACK, SAT_LIST (group 11), the enum values; no other caller used the removed ids.
- Web V1 aliases for the 24 old labels (hop start and end: Hz / 1000). Sim: stubs.c defines the GPS, APRS, crypt and hop values and counts the hop restart and key reload.
- Tests: test_settings pins all 24 rows to the store (failed with the APRS beacon's zero text removed: row 100) and `test_hop` (failed with st_step's hop rate case removed). test_menuwalk: groups 10 to 11, positions +1 (failed before the move). panelsim set: the 24 in the value-alone walk, plus restart on a change alone, no restart from the crypt rows, the refused hop, rate snap, kHz to Hz; failed with the change test forced true (`if (1)`: "row 119: the hop: restarted with no change").

## Checks (main 4874cd63, fork 1fd5230f)

- Build: rc 0, 36 warnings, layout ok, eeprom ok, bool order 0 failing of 175, flash guard 59/0. Bank 1 free 68,796 B (base 67,420); after group 7 alone not measured. ELF `/home/user/Work/pmr171-open-source/build/flash/settings-g7-10-1fd5230f.elf`.
- test_settings 6,243,286/0 (the hop rows' ranges walked), test_menuwalk ok, test_uiapps 30,681/0, node --test web/test/ 263 pass 0 fail, panelsim set scene rc 0.

## Next

Coordinator: full panelsim and `make check test`. Then group 11 and `menu-out`. On the radio: each row once, restart, values kept; no TX.

## Group 11

- Rows, main 11eb2e37, fork 9edaa05d: Import channels and Load channel sets (actions; first press asks, second does it, refused in TX), System Info's Firmware, Based on, Build, Bootloader, CPU, Flash, RF board, RAM, EEPROM, Audio codec, Real time clock, Licence (info, UHSDR's texts), Calibration (435, info: imported or not), GPS fix (info), Satellite tracking (on/off, `Pmr171Sat_Menu` on a change), Satellite (0-15, text the set's next pass, new flag ST_F_GLUE), Track satellite (action, `Pmr171Sat_Pick`). New page action UA_A_ACT. No TX flag (UHSDR's cases had none). Keys 0x1000 + 9 to 26.
- Out: the 21 System Info entries (group line and empty `infoGroup` kept, as for earlier empty groups), GPS FIX, SAT TRACK, SAT LIST, Import Channels, Load Channel Sets, and their 5 cases. Left out of the table: Display, Disp. Controller, Oscillator, SI570, Touchscreen, Twinpeaks, Backup RAM battery, HW licence. Kept: `UiMenu_GetSystemInfo` (the info rows, the About app and `pmr171_menu_glue.c` call it); the CONFIG ids in `action_ids` (pmr171_menu_glue.c).
- `tools/settings-rows-check.py` (main 1d42d675): every §1 row by store id or label, and no UHSDR entry left for one; failed with the Calibration row taken out ("PMR171_CALIB_IMPORTED (435) not in the table"). Fails today on one row: group 7's "Time (shown only when set by hand)", RTC hour, min and seconds, not in the table (settings-g7-10 left it). Not in `make check` yet.
- Left for `menu-out` (`--list`): 273 entries, counted with those under `#if`: BASE 34, CONF 79, DISPLAY 26, CW 18, FILTER 19, POW 50, MEN2TOUCH 5, BLUETOOTH 1, DEBUG 41.
- Tests: test_settings pins 435 (failed unpinned: "every row with a store id is pinned"); the info row check widened for glue text and the 2-choice calibration row; test_menuwalk's SAT pins moved to the table (failed before the move: lines 293, 298); test_uiapps' action check takes UA_A_ACT. Web: no V1 alias needed (none of these is a stored V1 setting); node tests pass unchanged.
- Checks: build on fork 9edaa05d rc 0, 36 warnings, layout ok, bank 1 68,820 B free (base 68,796); ELF `/home/user/Work/pmr171-open-source/build/flash/settings-g7-10-9edaa05d.elf`. On main 1d42d675: test_settings 6,243,835/0, test_menuwalk ok, test_uiapps 30,934/0, node 263/0. Panelsim on c4a5f1a8 (stub fix only): scenes setsys, setsysimp and set, run alone through `mainbuild.build()` and qemu, rc 0. PNG boxes not checked (full panelsim: coordinator).
- Next: the Time row in group 7; the check into `make check`; on the radio each System row once, Import channels twice.

## Time row

- Rows, main 004bacb3, fork 5f0570ab: "Time: hour" (0-23, UTC), "Time: minute", "Time: second" (0-59), keys 0x1000 + 27 to 29, after Time zone; three rows, one per UHSDR entry (default chosen: labels and help). Set: Rtc_GetTime, daylight saving none, store operation set, HAL_RTC_SetTime on a change alone, as UHSDR's cases. New flag ST_F_HAND and `st_shown`: `ua_set_rows` hides them unless the clock is set by hand (glue `st_clock_src`, weak 0 on hosts). Out: "RTC Hour", "RTC Min", "RTC Seconds" entries and their 3 cases; enum values kept; no other caller. No TX flag (UHSDR's cases had none).
- Tests: test_settings `test_time` and test_uiapps' hidden check both fail with `st_shown`'s condition forced true ("Time row 0 with the clock 0"; "13 of 13"). test_uiapps' every-row walk now runs with the clock set by hand (fails with Time hidden: 153). Panelsim set: RTC set once per change, none without, other fields kept, shown by hand alone (stub HAL_RTC_SetTime added); not compiled or run here: coordinator.
- Rows check: `make check` in firmware/ (target check-rows, skipped without ../uhsdr): 57 rows of §1, 0 failing; its negative (Time rows out of a copy in build/) fails as wanted. ALIAS now names the three labels.
- Checks on main 004bacb3, fork 5f0570ab: test_settings 6,244,429/0, test_menuwalk ok, test_uiapps 32,107/0. Build build rc=0, warnings 0, layout lines ok: 2, bank 1 free 68808 B; ELF /home/user/Work/pmr171-open-source/build/flash/settings-g7-10-5f0570ab.elf.
- Next: coordinator, full panelsim and `make check test`; on the radio, Clock to set by hand, each Time row once.
