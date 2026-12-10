# radio-check-3: master 6ebaf4bf on the radio, receive only (10 Dec 2026)

Brief `docs/briefs/radio-check-3.md`. Build `merge10-57cc9424.elf` (master 6ebaf4bf, fork 57cc9424). Run 13:04-13:25 UTC. Scratch and evidence: `$CLAUDE_JOB_DIR/tmp/rc3/` (`rc3.py`, `rc3.sh`: radio-check-1's and -2's scripts with the new ELF, plus the CAT and receive rows). Receive only: keys sent SPLIT (9), R/X (5), RF (0), LEFT (7), RIGHT (6), UP (17), DOWN (18), MENU (10), with long on 9, 0, 5; no PTT, long 1-4, TUNE or `.`; CAT sent only 0x0A (mode 1 or 6, d1 0), 0x0B, 0x2D, 0x2E, 0x28 and the controls below; no 0x00, 0x07, 0x0C, 0x21. No key-up.

1. Install: PASS. No openocd, ttyACM0 free. `flash-boot-test --write`: sectors 1-7 and 8-9 read back ok, running (record 20261210T130403Z-flash-boot-test). `pmr171_calib_imported` 1; `diag` "problems: none"; the store headers (sector 10) and data (sector 12) as before, not written.
2. radio-check-1's rows: PASS, each equal to radio-check-1's results.
   - Modes (14.2 and 3.503 MHz): link 56 pairs each way 0 fails, link 6-7-6 gives 6, 7, 6; CAT 42 pairs 0 fails, CAT 5, 8, 9 leave the mode; link-set-then-CAT and CAT-set-then-STATE read-backs are the same as radio-check-1's (`modes.json`, only the 0x0B bytes that cat-fill now fills differ).
   - Power step: 5 -> 8 -> 5 by STATE_SET, read back by STATE both times (`power.json` equals radio-check-1's). CAT 0x28 answered with no data, as in radio-check-1.
   - Settings: `settings.json` equal to radio-check-1's: 359 off, 488 64, 489 off, 409 off, 551 all, 817 Allow, no font row.
   - USB control restart: "USB control" Allow before and after a reset by openocd; link back 5.0 s after, access byte 2 (granted, no prompt).
3. radio-check-2's rows: PASS, the same readings as radio-check-2 (state words; the screen was not looked at).
   - SPLIT: flag 0 -> 1 -> 0. R/X: mode 0 -> 1 -> 2 -> 0; panel (long): RIT 60 Hz, XIT 40 Hz; `ts.rit_value` 3 in RIT, 0 in XIT; offsets back to 0 by LEFT keys, mode off.
   - Panels: SPLIT long (st.panel 4): TX tone 0 -> 1 -> 0, `ts.fm_subaudible_tone_gen_select` 0 -> 1 -> 0; RF long (7): Format 0 -> 1 -> 0 in the panel's value (the setting behind it was not read: NOT KNOWN); R/X long (8) opened and closed.
   - The extra symbols (`x_split` 0x24009474, `x_rx0` 0x2400bb14, `x_rx4` 0x2400bb18, `x_tone` 0x2400949c) are on a scratch ELF copy only; `st.lto_priv.0` is at 0x2400b904, size 0x218, as before, and the key rows read as in radio-check-2.
4. CAT (3.503 MHz USB, a received signal): PASS.
   - 0x0B and 0x2D: S count (0x2D d0) 7, 7, 7; 0x0B carries mode 1 and the clock; both answered.
   - Controls set, the echo came back for each, and read back by 0x2E or 0x0B: 0x10 compression 3 -> 5 and 1 (0x2E byte 3); 0x26 tones d0 2, d1 3 (0x2E bytes 17, 18); 0x24 speed 10 (0x2E byte 16, then 31 = off); 0x2A XIT 70, 50, 60 (0x0B d14); 0x18 filter 14, 13, 12 (0x0B d15); 0x19 NR on (0x0B d12 1), 0x1A NB on with NR off (d12 2), both off (d12 0).
   - A=B (0x1B d0 2) then 0x0B, ten times: 10/10 answered; echo 2.7-3.3 ms (one 14.7 ms), 0x0B 5.5-9.3 ms, all under 50 ms.
   - Finding (my script, not the firmware): the first CAT pass restored each control by comparing only 0x2E, which left NR on, NB on, XIT +10 and filter 14; `cat2` set them back one at a time with a 0x0B read after each (`cat2.json`), and the final 0x0B state read d12 0, d14 60, d15 12.
5. Receive, S count (0x2D d0) over four reads, mode byte of 0x0B, `diag` after each: PASS, nothing to compare to for the strength.
   - 10 m USB 28.400 MHz: 3, 2, 2, 2, mode 1. 10 m FM 28.600: 10, 10, 10, 11, mode 6. 15 m USB 21.200: 8, 7, 6, 5, mode 1. 15 m FM 21.300: 16 x 4, mode 6. `diag` "problems: none" each time.
   - Not known: whether the FM path edge at 28 MHz did what it should (no audio or signal-quality check was made; only the mode, the S count and `diag`).
6. End state: link STATE 3.503 MHz LSB (mode 0), power step 5; split 0, `ts.rit_value` 0, RIT and XIT 0 Hz; "USB control" Allow (817 = 1); `diag` problems none; `pmr171_calib_imported` 1; the sector 10 and 12 headers unchanged by this run (not decoded, so "store valid" is shown only by diag clean and these). Radio left on this build. Compression, tones, speed (off), NR, NB, XIT, filter back at their starting values by the read-backs above.
   - A stray `rc3.sh split` ran at the end by my mistake (two SPLIT presses, net 0): split read 0 afterwards (`final`).
No device timers, alarms or ringing set; no openocd or process of mine left.
