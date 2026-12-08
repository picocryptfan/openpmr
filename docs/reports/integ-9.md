# integ-9 report

Main `integ-9` (from c9cd5415): tuner-switch 13e8f2f5 as b7d1f01b, owner-asks 2bc06fd9 as f765aec4, scope-out 33cb3638 as 0b1f4424 (clean), js8-first 26c1bde0 as 1b3dc65b (clean).
Fork `integ-9` (from 40e15d1b): tuner-switch 9cad5af3 as 18aa6756 (clean), owner-asks 10ddf54c as 63a3847d, scope-out fcea41bf as 27a443e0 (clean).

Conflicts, all resolved by keeping both sides:
- `tools/panelsim/check.py` MAIN_SCENES (tuner-switch, then owner-asks): unioned; master's zoom/aprs scenes, tuner-switch's tunoff/tunon/tunmatch/tunfail, owner-asks' modelask/modelno/modelyes/modelown/modelrx/modelnone.
- `tools/panelsim/main/sim_main.c` unknown-scene test: master's `!zoom` and tuner-switch's `!tun` both kept.
- `firmware/settings/settings.h` row enum: settings-g89's groups 8 and 9 kept, then System as owner-asks set it, `ST_R_FWUPDATE, ST_R_MODEL_ASK`, matching the auto-merged table order in `settings.c` (Firmware update, then Model check 671).
- `firmware/test/test_settings.c`: TX-flag list has both settings-g89's rows and `ST_R_MODEL_ASK`; stored-row list has both sides' rows.
- Fork `pmr171_uiapps_glue.c` get and set switches: settings-g89's cases and owner-asks' `ST_R_MODEL_ASK` cases both kept; owner-asks' METER comment dropped from its moved line, master's copy stays on the METER line. No code fix was needed beyond the merges.

Host tests of the conflicted files, on main 1b3dc65b (fork 27a443e0): test_settings 230302 checks 0 failed, test_menuwalk ok, test_uiapps 25573 checks 0 failed.

Build `tools/build-uhsdr.sh firmware-pmr171` on main 1b3dc65b + fork 27a443e0: rc 0, 134 s, warnings 36, errors 0, flash guard 59 checks 0 failed, layout ok, bank 1 847592 B used and 69912 B free (floor 65536 B), bool order check 173 files 0 failing.
Not run here (the coordinator's merge check): the whole panelsim, which covers the check.py and sim_main.c conflicts, and `make check test`.
