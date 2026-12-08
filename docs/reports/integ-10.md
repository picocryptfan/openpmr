# integ-10: nor-flash, tuner-start and hw-unknowns merged, for test.8

Main `integ-10` (base 1eee1359, on master 93f42278): tuner-start 67f5c981 as a6f85633, nor-flash bdd16c06 as c5153289, hw-unknowns 6aa49d51 as f8af9c65.
Fork `integ-10` (base pmr171 27a443e0): tuner-start 4b2506b7 as 7e1b2fd5, nor-flash 508a07df as cafba456.
Conflicts: none in either repository; no code changed by this job.
Master gained 0f815999 (STATUS.md only) after the base; not merged in, per the leave-alone list.

Build, `tools/build-uhsdr.sh firmware-pmr171` on main f8af9c65 + fork cafba456: rc 0, warnings 36, errors 0, flash guard 59 checks 0 failed.
Bank 1: 850,084 B used, 67,420 B free (floor 65,536 B: 1,884 B above it). Sectors 8-9 230,533 B.
Checks: layout ok, legacy ok, eeprom ok, nor ok (guard list 03 05 9F 5A AB 90, no writer, Pmr171Nor_Xfer gated), pins ok (50 of 50 on the allow-list), saicheck 15 of 15, every negative test ok, bool order 175 files 0 failing.
The build log has one line "tail: error writing 'standard output': Broken pipe" from inside the build script; the summary and checks after it all printed. Its cause is not known; reading the script's layout step would settle it.

Host tests on f8af9c65: test_expander all pass (fuzz 200,000 calls, 0 write cycles, 0 TX glitches), test_tuner 576 checks 0 failed, test_norflash all passed, test_bk_glue all passed. The three without a count print none.
Not run here, per the brief: the whole panelsim and `make check test` (the coordinator's merge check).
