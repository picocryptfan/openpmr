# settings-move (job 3, part 1): Display and Sound into the Settings app

Brief `docs/briefs/settings-move-1.md`; base settings-link aac1c169 / fork 20f6ac20. Bank 1 started 65,948 B free (412 above the 65,536 floor).

- 1 Display, fork 1e4ab472, main 40a5726c: key light (495), LED brightness (496, reversed), signal in dBm (359), spectrum speed (81), waterfall speed (291), waterfall colours (179). Removed: menu entries and handler cases Scope 1/Speed, Wfall 1/Speed, Wfall Colours, dBm display, KEY-LED, LED_BRIGHTNESS (the shared case took BACKLIGHT's dead case with it; its entry went in job 2). Bank 1 free 66,452 B (+504).
- 2 Sound, fork 28a54112, main a29ade6d: beep pitch (308, by 25 Hz, the tone remade and a beep, as the menu), volume limit (10, the volume brought under it), handset volume (488, stored only, no menu item had it), line out (372, Codec_VolumeLineOut), RX bass, treble (360, 361), RX EQ 500 Hz, 1 kHz, 2 kHz (649-651; AudioDriver_SetProcessingChain), Bluetooth volume, mic, music (492-494, under PMR171_CAT). Removed: Max Volume, Lineout Gain, Key Beep Frequency, RX EQ Bass/Treble/500Hz/1kHz/2kHz, BT Volume, BT Mic Level, BT MUSIC Volume; the EQ case keeps only the TX bands. Bank 1 free 66,548 B (+96; +600 in all).
- Version 1 backup aliases in `web/settings.js` `V1` for all 17 removed items (LED_BRIGHTNESS reversed as BACKLIGHT's).
- Tests: `test_settings` test_s1 (every §1 row of groups 1-2 in the table, in its group), test_display, test_sound (per kind), and 18 new rows pinned to the store's ids in test_fork; they don't compile on the base (rows absent), so they failed before. Panelsim scenes `setdisp`, `setsound`.
- Finding for the coordinator: `firmware/test/test_menuwalk.c` lines 207-208 pin the five RX EQ menu items this job removes, so test_menuwalk fails 10 checks (all of them those pins). Left unchanged (an assertion is never dropped by a job); suggested: move those five pins to the table (test_s1 already covers them) and keep the TX five.
- Not done (budget): item 3, the settings-link review's minor findings (SET_DESC past a row's choices ERROR 3, vectors 0x87-0x89, a TX policy refusal's reason to the page, `docs/protocol.md`, a host test of the glue's write path).
- Dead code left, not in scope: CONFIG_BEEP_VOLUME's handler case (its entry went in job 2).
- Defaults unchanged: TX lock off, TX range Filters.

Checks (fork 28a54112, main a29ade6d): firmware-pmr171 rc 0, 37 warnings, bool order 0 failing, layout ok, bank 1 66,548 B free. node --test web/test/: 251 of 251. firmware-pmr171-rx rc 0, 37 warnings, bank 1 123,440 B free; both rc 0, firmware 38 warnings, bootloader 5. Panelsim (main fe916bf7, after its stubs commit; the first run failed to link without them): 74 of 74 scenes, setdisp and setsound ok. `make -s -C firmware check test` (main fe916bf7): rc 2, test_menuwalk failing its 10 RX EQ pins (above); the recipe stops there, so the tests after it did not run in that pass; test_settings (21,293 checks) and test_uiapps (8,499) run alone: 0 failed. Logs: `$CLAUDE_JOB_DIR/tmp/sm-1/`.

Next: item 3 above; groups 3 Transmit onward (`docs/settings-app.md` §1); the menuwalk test change.
