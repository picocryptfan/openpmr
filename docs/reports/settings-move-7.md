# settings-move-7

Base main 68a33301, fork ca4e1b2f. Deviation: one commit per repository for FT8, Olivia, the text decoder and WeFax together, the part 6 review's three FM fixes in the same main commit (the call budget).

- CW threshold (main f47cfcb9, fork 11920550): the table's lo, hi and step widened from int16 to int32, no scale: it cost 828 B of sectors 8-9 (8 B a row), under the 2 KB bar, and keeps one way to read every row, so the page, SET_DESC_R's step and SET_VALUE carry the real value. Row 410, 1000-50000 in 500, set as UHSDR's menu did (the value alone). Modes' description: "CW, FM and the digital modes." Removed: the "Signal threshold" item and MENU_CW_DECODER_THRESH's case. V1 alias "signal threshold".
- Digital modes (main 8cfd434e, fork 15442d0e): FT8 decoding (523, off/FT8/FT4/JS8 x4/WSPR/Olivia), FT8 TX watchdog (524, 1-30 min, TX), Olivia pair (667, 16 names from the glue's pairs, TX), Olivia centre (668, 500-2500 Hz in 10, TX), text decoder (540, 8 choices), WeFax lines/min (660), WeFax IOC (661), each the value alone as UHSDR's menu set it. Items and cases removed: CONFIG_PMR171_FT8, _FT8_WD, _OLIVIA_PAIR, _OLIVIA_CENTRE, _DECODER, _WEFAX_LPM, _WEFAX_IOC; no other caller, none kept. V1 aliases for the seven labels.
- Defaults chosen: the watchdog and Olivia's pair and centre carry the TX flag (they set what and how long Olivia and FT8 send); FT8 decoding does not ("Receive only"). The menu's "OLIVIA BUSY/REFUSED" status is not on the page.
- Part 6 review: (a) panelsim checks the burst clears tone_burst_active, (b) the CTCSS stubs keep the frequency, checked for choices 1 (67.0 Hz) and 13 (100.0 Hz), (c) the 57th tone reads "no tone", not "off": test_settings line 50 wants every choice's name distinct, and choice 0 is "off".
- Test change: test_menuwalk line 350 used store id 668 as one not in the table; 668 joined it, so the check uses 669.
- Bank 1 / sectors 8-9 free: after item 1 70,328 B / 41,271 B.
- Tests and the edit each caught: int16 restored: test_settings 43, 65, 262 (row 67's range, clamp, pin) and 304 (text "-15536"). The old menu structure restored: test_menuwalk 193, all 7 items. Olivia pair's TX flag dropped: test_settings 126.

Next: build and layout on 15442d0e; panelsim; FreeDV (submode, squelch on, level), FT8 station (text), CW practice and break-in; group 7 Position and time.
