# dsp-fix report

Branch `dsp-fix` here (last code commit d732a7e9) and in the fork (aa94a1d9). Code read, no radio.

- NR, spectral and LMS: flag never set. The NR key (`UK_A_NR`, uikeys.c:29) and long DSP (`UK_A_NR_OFF`, :30) had no case in pmr171_uikeys_glue.c's key switch and fell to "Not in this image yet"; the DSP panel had NR type and strength but no NR switch, and NR strength only sets alpha while NR is on (pmr171_cat_glue.c:302). Fix: an NR row first in the DSP panel (`UK_MENU_NR`), the NR key toggles NR, long DSP turns the DSP state off; the state logic is in `firmware/dspctl` (NR and the auto notch keep each other).
- Noise blanker: set but too weak at its default. NB level defaults to 0 (ui_configuration.c:150) and `is_dsp_nb_active` needs it above 0 (ui_driver.c:426), so the panel's NB on blanked nothing. Fix: NB on at level 0 takes level 6 (ui_menu.c, MENU_PMR171_DSP_NB; `DSPCTL_NB_DEFAULT`, my choice).
- Auto notch, manual notch, TONE: reach `ts.dsp.mode` through DSP Mode and are read in the receive path (audio_driver.c:2395, the manual notch's biquad at :767); no fault found in the code. The panel now redraws every row when one changes the DSP state or NB, so the rows no longer show stale on/off.
- The receive path: audio_driver.c:2393-2476 runs NB, NR and the notches in the PMR-171 build (USE_ALTERNATE_NR, USE_LEAKY_LMS, USE_LMS_AUTONOTCH on). NR runs only at the 12 kHz rate (narrow SSB/CW filters), the NB up to 24 kHz, none in FM. NR strength 160 (alpha 0.959) left as is: not checked by ear.
- Tests: test_dspctl (new; failed before, the module did not exist), test_uikeys `test_dsp_nr_row` (failed before: no NR row). test_uikeys' DSP row list and its row-step count updated for the 10th row (the old count overran the list and crashed: I re-ran that crash once to read it).
- Checks: `make -C firmware check test` on 18ad4922 stopped at test_uikeys:499 (fixed in d732a7e9); on d732a7e9 test_dspctl and test_uikeys (12312 checks) pass. The tests after test_uikeys in the Makefile have not run on this branch.
- Build `firmware-pmr171` on fork aa94a1d9: exit 0, 0 warnings, flash guard 59/0 failed, layout ok, bank 1 70720 B free. ELF `build/flash/dsp-fix-aa94a1d9.elf`.
- Shared files touched: `uikeys.c`/`uikeys.h` (one row, one enum value, rows max 10), ui_menu.c's DSP NB case (one line). No new store ids.
- Listen for, on SSB with a narrow filter: NR key or the DSP panel's NR row hisses less; NB on (level 6) cuts ignition-type clicks; auto notch removes a steady carrier tone.
- Next: rerun `make -C firmware check test` on d732a7e9 in full.
