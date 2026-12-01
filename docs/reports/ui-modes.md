# ui-modes: the mockup's text and FT8 home screens on our decoders (report)

Main `ui-modes`, fork `ui-modes`. No builds, no device calls.

## Done

1. Home by mode (main `5d07302`, fork `7d230374`): `firmware/uimodes` holds HOMEOF (`um_home_of`), the keys of `DECK` and `FTK` (`um_press`) and the key lines; fork `pmr171_uimodes_glue.c` reads the mode each pass. CW, DIGI RTTY and DIGI BPSK open the text screen; USB with FT8 or FT4 decoding on (the FT8 SET item) opens the FT8 screen (the radio has no FT8 mode of its own); the rest keep the main view. The screen reopens whenever the main view would be home and free (no menu, panel, list, typed frequency or apps), so hold MENU goes to the apps grid and hold MENU there comes back to the mode's screen, as in the mockup.
2. Text screen: UHSDR's CW, RTTY and PSK decoders' characters (`UiDriver_TextMsgPutChar`, the audio interrupt included) go through a 256-byte ring into 32 lines wrapped at a word. Stats: CW the decoder's WPM ("No CW heard" at 0, "CW decoder off"), RTTY baud and shift, PSK "BPSK31": no SNR, IMD or SQL (the decoders give none). ▲▼ scroll back with "▲ n back"; MENU says "Sends: off in this receive-only image"; the other keys do their main-screen job (the knob tunes).
3. FT8 screen: the last slot's decodes from the FT8 glue (`Pmr171Ft8_Decodes`, a list counter), dB, Hz and message, CQs in amber, the picked line in amber; the slot timer, parity and bar from `Pmr171Ft8_State`'s UTC; knob and ▲▼ pick, ◀▶ sort (time, SNR, CQ first), A/B the slot parity (stored only). Calling, answering, auto-call: nothing, the key line says so.
5. Plan: `docs/device-runs.md` § "Plan: the mode's home screens (ui-modes)".

Host test `test_uimodes`: 100 checks, 0 failed, on its first run.

## Not done, and differences from the mockup

- Item 4 (pictures): not done, calls ran short.
- The small spectrum on the text screen is a placeholder line ("Spectrum: in a later image"); the strip has no filter width, AFC or NR; ◀▶ AFC nudge and the knob press's call marking show "comes in a later image"; the text screen has 9 rows, not 10 (the key line keeps 210-228).
- FT8: no QSO column content ("(none yet)", "Receive only"), no clock on the strip; the frequency is `df.tune_new` (in CW without the CW offset).
- The fork files were not compiled: `make -n`'s command line, stripped of its dependency flags, lacked the board defines, so `-fsyntax-only` stopped in `uhsdr_board_config.h`. The coordinator's build is the first compile of `pmr171_uimodes_glue.c`.
- Unchecked: UHSDR's own draws (frequency, filter, the text message line) over the two screens; whether UHSDR's MODE key reaches DIGI on this image.

## Checks

- `make -s -C firmware check test` on main 5d07302 (firmware/ unchanged since): no FAIL or error lines, test_uimodes 100 checks 0 failed, test_uiapps 848 0 failed; log `~/.claude/jobs/8d7d82b5/tmp/modes-checks.log`.
- panelsim on main 0102d20, fork 7d230374: 9/9 scenes, 0 new fork warnings. Its first run, on 3f3a495, failed: its host link of `ui_driver.c` lacked `Pmr171UiModes_Char`; fixed with a stub in `tools/panelsim/main/stubs.c` (0102d20). It compiles `ui_driver.c` with the hook, not the new glue.

## Next

Pictures (item 4); the small spectrum from UHSDR's FFT data; the device plan once built.
