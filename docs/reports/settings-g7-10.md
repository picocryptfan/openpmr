# settings-g7-10: groups 7 and 10 into the table

Branch `settings-g7-10` in both repositories (base main 560f1bde, fork 811c603f).

- Group 7, main 7fef91fc, fork 3602316e: GPS 541, GPS sets the clock 542, grid from GPS 543, APRS beacon 544 (0 "off", min), SSID 545, path 546, symbol 547, KISS TNC 548. Setters set the value alone, as UHSDR's cases did. No TX flag (none was in the link's `tx_ids`). Cases and menu entries out: CONFIG_PMR171_GPS, _GPS_CLOCK, _GPS_GRID, _APRS_INT, _SSID, _PATH, _SYM, _KISS_TNC; kept: GPS_STATE (GPS FIX), SAT_TRACK, SAT_LIST (group 11), the enum values. Sim: stubs.c defines the GPS and APRS values (their glue isn't built there).
- Tests: test_settings pins the 8 rows (failed with the APRS beacon's zero text removed: row 100); panelsim set's value-alone walk has the 8 rows (set scene rc 0 on the uncommitted tree, not shown failing).

## Next

Group 10 (crypt 619-623, hop 624-636).
