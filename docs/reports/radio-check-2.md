# radio-check-2: dead-keys on the radio, receive only (10 Dec 2026)
Brief `docs/briefs/radio-check-2.md`. Build `merge4-71379178.elf` (master d944c89c, fork 71379178). Receive only: keys sent were SPLIT (9), R/X (5), RF (0), LEFT (7), RIGHT (6), UP (17), DOWN (18), MENU (10). No PTT, long 1-4, TUNE, `.`, no CAT, no key-up. Run 08:13-08:21 UTC. Scratch and logs: `$CLAUDE_JOB_DIR/tmp/rc2/` (`rc2.sh`).

How the state was read (the `symbol` row reads only the first 64 words of a symbol, so the earlier run missed the split flag): a scratch copy of the ELF with four added symbols (`objcopy --add-symbol`, size set to 4 by `setsize.py`) at addresses from `gdb -batch -nx -ex 'print &ts.<field>'`: `ts.vfo_mem_mode` 0x24009474 (split = bit 0x80), `st.rx` 0x2400bb04/08 (the key state's R/X mode, RIT and XIT in Hz, `st` = `st.lto_priv.0` at 0x2400b8f4, 536 B), `ts.fm_subaudible_tone_gen_select` 0x2400949c. `ts.rit_value` is ts+4 (inside the first 64 words), `st.panel`/`st.row`/`st.val` inside `st`'s first 64 words. Read only, the runner's guards ran on every read; the runner itself is unchanged.

1. Install: PASS. No openocd, ttyACM0 free; `flash-boot-test --write`: sectors 1-7 and 8-9 written, read back ok, running (record 20261210T081357Z-flash-boot-test). `pmr171_calib_imported` reads 1.
2. SPLIT short: PASS. Split flag 0, press, 1, press, 0 (ts.vfo_mem_mode bit 0x80); rit/xit untouched.
3. R/X short: PASS. Mode 0 (off) -> 1 (RIT) -> 2 (XIT) -> 0. Panel (R/X long) opened (st.panel 8); RIGHT x3 on RIT: panel value 60 and st.rx RIT 60 Hz; DOWN to row 1, RIGHT x2: XIT 40 Hz. With the panel closed and R/X off, `ts.rit_value` stays 0; R/X -> RIT: `ts.rit_value` 3 (steps of 20 Hz), mode 1; -> XIT: `ts.rit_value` 0, mode 2, XIT 40 Hz held; -> off: 0. Then LEFT x3 and LEFT x2 in the panel: both offsets 0, mode off, panel closed (final state: split 0, rit_value 0, sel 0, RIT 0 Hz, XIT 0 Hz).
4. Panels: PASS for opening and closing; the setting read-back differs by panel:
   - SPLIT long (CTCSS), st.panel 4: TX tone 0 -> 1 with `ts.fm_subaudible_tone_gen_select` 0 -> 1 -> back to 0. Closed by MENU, st.panel 0.
   - RF long (USB audio), st.panel 7: Format 0 -> 1 -> 0 in the panel's own value. The Settings 436 / 79 variables behind it were not located, so whether the setting itself changed is NOT KNOWN; the gain row showed 3 before the panel loaded and 12 after (the real value). Closed by MENU.
   - R/X long (RIT and XIT), st.panel 8: opened and closed; its two rows tested in row 3 (panel value and `ts.rit_value`/st.rx agree).
5. End state: split off, RIT and XIT off and zero, radio on this build; `diag` "problems: none". "USB control Allow" was not touched and not read (no row found for it); the store: `flash-state` shows sector 10's store header and sector 12's data, I did not decode them, so "store valid" is NOT KNOWN beyond no write by this run (the store is outside sectors 1-9) and `diag` clean.

Not shown: the screen (the strip's "RIT +120"/"XIT -200" text, the panels' look) was not looked at; only state words were read. XIT's effect on TX frequency is not tested (no key-up).
No device timers, alarms or ringing set; no openocd or process of mine left.
