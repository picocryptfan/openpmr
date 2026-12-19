# carry-across: ft2-radio and store-v3-fix-3 into the one repository (issue #2)

Brief `docs/briefs/carry-across.md`. Both branches from master 5615580f.

## feat-ft2-radio (old main e33da0f8, fork 0c7b8d6c3)
- Merge f790f7cf: 2 conflicts, both kept: `tools/swd/run.py` (master's knob, dial and last key-up diag lines and FT2's decode-time line, all read), `tools/swd/test_run.py` (both tests). swd tests on the merge: 293 passed.
- Port 41d626dd: fork base bdbb13ef. 3 files merged clean (ft8_glue.h, olivia_glue.c, uimodes_glue.c); 2 with conflicts, both kept: `Makefile` (master's sbflip and FT2's ft2.c, its include), `pmr171_ft8_glue.c` (master's sideband-free with FT2's engine: either sideband in the TX check and the run's stop test, `fx_tx_sideband` on FT2's send too, the feed through master's `feed_prep` into FT2 or FT8).
- d6220e3a: `make -C firmware test` failed on the carried glue (`build/test_send_glue`: `ft2.h` not found); the send-glue tests now build `ft2/ft2.c` with `-Ift2`. test_send_glue 72/0, rx 7/0.
- Checks on a4bbe23f (`job-checks.sh . firmware-pmr171`): panelsim rc 0, `pytest tools/swd` 346 passed; build rc 1: 36 warnings (baseline 37), layout FAIL, bank 1 61,344 B free, under 65,536 (master 66,088). Not fixed: FT2's size, the old build never got here.
- `make -C firmware check test` on d6220e3a: rc 2, test_settings 1 of 6,426,126 failed (`test_settings.c:58`, row 112: choices match the range). Cause not traced (calls); the old branch changed one line of `settings.c`. Web on 41d626dd: 300 of 302, the old branch's own 2 (9 is FT2 now), left to the coordinator.
- Draft pull request #5.

## fix-store-v3 (old main d0977f09, fork 2a4ff909a)
- Merge 7aff2929: 5 conflicts, all kept both sides: `docs/device-runs.md` (both sections), `firmware/Makefile` (master's sbflip, filtsel, bandfollow and osc-own tests with test_chs2 and the storedump flash-store rule), `tools/panelsim/check.py` and `sim_main.c` (master's note scenes and the rs scenes; both scene branches), `tools/swd/test_run.py` (both tests).
- Port df2193be: fork base 08566dd3, 16 files, all merged clean, none added or deleted.

- Checks on df2193be (`job-checks.sh . firmware-pmr171`): firmware check test rc 0, panelsim rc 0, `pytest tools/swd` 374 passed; build rc 1: 36 warnings, layout FAIL, bank 1 60,592 B free, under 65,536. Not run: web tests, `pmr171/` tests (calls).
- Draft pull request #6.

## Next
- Both: bank 1 over the floor after the carry (each branch's next job). feat-ft2-radio: test_settings row 112, the two web tests. fix-store-v3: web and `pmr171/` tests.
