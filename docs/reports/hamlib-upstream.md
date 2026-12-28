# Hamlib pull request: PMR-171 split, levels and tuner (21 Dec 2026, not sent)

Local branch `pmr171-levels` in `~/Work/hamlib`, from Hamlib master `814b01163`, not pushed anywhere: `6e2775a44` split, `5a6e2db67` levels, `c62b57a99` tuner, `c2b2de2e3` the S-meter scale, `ac831395f` the tuner config, `08f351a5d` the tuner read on OpenPMR firmware, `ed834ba85` a refused PTT, `142a16888` its wait. `tools/hamlib/pmr171-levels.patch` is `git format-patch --stdout master..pmr171-levels`, and `git apply --check` takes it on master. The code is the one in `41e56c577` (the catsim run's) less one doubled separator line.

## Pull request text

Title: guohetec: PMR-171 split on 0x1C, RFPOWER and meter levels, TUNER

Eight commits for the PMR-171 driver in `rigs/guohetec/pmr171.c`:

1. `fix(guohetec): set PMR-171 split with command 0x1C`. The radio sets split with command 0x1C (data 1 on, 0 off) and echoes it. The driver sent command 0x07, the PTT command, with 0x1C as its data byte, and the on/off value went to `pmr171_send_cmd2()`'s response flag, so it never reached the radio. Split now goes out as 0x1C through a new `pmr171_transact()`, which checks that the reply carries the same command and a good CRC; a missing or wrong reply fails the call.
2. `feat(guohetec): PMR-171 RFPOWER, S-meter, power meter and SWR levels`. Set RFPOWER with 0x28 (0-100); get RFPOWER returns the value the driver last set, since no command reads it back. RAWSTR, STRENGTH, RFPOWER_METER and SWR come from the meter command 0x2D: the S-meter (0-33) in receive, the power bar (0-127) in transmit, and the last TX reading of the lower meter for SWR (value x 4). RFPOWER_METER is the bar's share of full scale, because the reply doesn't say which power range the radio is in.
3. `feat(guohetec): PMR-171 TUNER function`. 0x21 with data 0 or 1 is a short press of the TUNE key, a toggle, and nothing reports the tuner's state, so the driver presses only when the state asked for differs from its record.
4. `fix(guohetec): PMR-171 S-meter count runs 1-33 on UHSDR's table, not 0-15`. The radio sent count 18 on a receive signal, which the driver clamped to 15. The firmware takes the count from UHSDR's S_Meter_Cal_dbm table: 1 below S1, a count per half S-unit to 18 at S9, then 5 dB a count to 33 at S9+75. RAWSTR now runs 0-33 and `str_cal` follows that table.
5. `fix(guohetec): refuse a PMR-171 TUNER set until the tuner state is known`. A press from an unknown state inverted an on tuner. A new config, `tuner` (unknown, off or on, `-C tuner=on`), gives the state the radio shows; until it is given, a TUNER set is refused with "Feature not available" and nothing is sent.
6. `feat(guohetec): read the PMR-171 tuner state from OpenPMR firmware`. OpenPMR, a UHSDR-based firmware for the radio, reports the tuner state in bit 6 of 0x0B data byte 21 (the stock leaves it 0) and answers command 0xF0 with "OPMR" and a layout version; the stock has no 0xF0 and echoes the frame or sends nothing. `pmr171_open()` sends 0xF0 once. On OpenPMR firmware, TUNER get reads the state from 0x0B and TUNER set reads it first and presses only when it differs, with no config needed; on the stock nothing changes.
7. `fix(guohetec): PMR-171 PTT on reads the radio, and gives a refusal back`. The radio echoes 0x07 whether it keys or refuses, and `set_ptt` saved every set as done, so a refused PTT read as TX. After PTT on the driver reads 0x0B until it shows TX, for 500 ms at most. If the radio stays in receive the driver sends PTT off and returns `-RIG_ERJCTED`. PTT off with no answer returns `-RIG_ETIMEOUT`.
8. `fix(guohetec): PMR-171 PTT on waits 1 s for TX`. OpenPMR firmware holds an HF key-up while its tuner relays move, for up to 630 ms, so a 500 ms wait could end a good key-up as refused.

Testing: each commit builds with no warnings in `pmr171.c`, and `make -C tests check TESTS=testguohetec` passes on the last one. The driver was tested against the radio's CAT protocol: split on and off, RFPOWER set and read, the S-meter in receive, the power meter and SWR in transmit, and the tuner on and off, all through `rigctl`.

Still to test on a radio:
- split on and off, and transmit on the other VFO with split on;
- RFPOWER steps across the radio's power ranges;
- STRENGTH against the `str_cal` table on real signals;
- RFPOWER_METER and SWR while transmitting into an antenna;
- TUNER: a set with no `tuner` config is refused and sends nothing; with `-C tuner=` set to the state the radio shows, one press when the state asked for differs and none when it matches (the 21 Dec run found the old first set inverted an on tuner).
- TUNER on OpenPMR firmware: the open sends 0xF0 and finds it; get matches the radio's TUNE state after a press on the radio itself; on stock firmware the open finds nothing and the config rule holds.
- RAWSTR and STRENGTH against the radio's S-meter bar, on a quiet band and on a known signal (the 21 Dec run read count 18 on 7.130 MHz). The 1-33 scale is from the source of the UHSDR-based firmware; the stock firmware's range is not known.

## For the coordinator (not part of the pull request)

- Push, once the radio run passes (the gh account is `picocryptfan`):
  `cd ~/Work/hamlib && gh repo fork Hamlib/Hamlib --clone=false --remote=false && git remote add fork https://github.com/picocryptfan/Hamlib.git && git push -u fork pmr171-levels`
  then `gh pr create --repo Hamlib/Hamlib --base master --head picocryptfan:pmr171-levels` with the text above.
- Hamlib's rules: `CONTRIBUTING.md` asks for a fork, a working branch, commits that compile without errors (and without warnings if possible), and review; `README.developer` §8.3.1 asks for a summary in each commit message, and §8.4 asks that each commit compile and that changes to `src/` or `include/hamlib` be discussed on the list first (none here: only `rigs/guohetec/pmr171.c` changes). No real name or sign-off is asked for, so the commits carry `trashphyer <trashphyer@pm.me>`. Commit subjects follow the `fix(guohetec):` / `feat(guohetec):` form of recent commits in `rigs/guohetec/`.
- Three commits, not two: the brief allowed reading "levels and tuner on their own" either way; levels and tuner as separate commits can be squashed before the push if wanted.
- The catsim 45/45 ran on `41e56c577`, not on these commits; the code differs by one doubled separator comment line. `~/Work/hamlib` is now on `pmr171-levels`, built (`make` rc 0) but not installed: `~/.local/hamlib-openpmr` still holds the `41e56c577` build. Rebuild and install it before the radio run if the run is to cover these commits exactly.
- Out of date: `docs/reports/hamlib-drv.md` line 46 names the local branch `openpmr-pmr171` and one local commit; the branch is still there, `pmr171-levels` is beside it.

Next: the coordinator's radio run with the patched `rigctl`, then the push above.
- hamlib-drv-4 (21 Dec 2026): `tools/catsim` now needs `tuner-bit` (#261: `cat_status_t.tuner_on`, `CAT_IDENTIFY`) merged into this branch before it builds. Its new rows `tuner-ours-get`, `-on`, `-same`, `-conf`, `-off` run on the harness as our firmware; the earlier tuner rows run on it restarted as a stock radio (`catsim SECONDS stock`). Not built or run here (the brief).
