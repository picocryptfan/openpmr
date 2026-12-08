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
