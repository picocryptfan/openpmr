# Hamlib pull request: PMR-171 split, levels and tuner (21 Dec 2026, not sent)

Local branch `pmr171-levels` in `~/Work/hamlib`, from Hamlib master `814b01163`, not pushed anywhere: `6e2775a44` split, `5a6e2db67` levels, `c62b57a99` tuner. `tools/hamlib/pmr171-levels.patch` is `git format-patch --stdout master..pmr171-levels`, and `git apply --check` takes it on master. The code is the one in `41e56c577` (the catsim run's) less one doubled separator line.

## Pull request text

Title: guohetec: PMR-171 split on 0x1C, RFPOWER and meter levels, TUNER

Three commits for the PMR-171 driver in `rigs/guohetec/pmr171.c`:

1. `fix(guohetec): set PMR-171 split with command 0x1C`. The radio sets split with command 0x1C (data 1 on, 0 off) and echoes it. The driver sent command 0x07, the PTT command, with 0x1C as its data byte, and the on/off value went to `pmr171_send_cmd2()`'s response flag, so it never reached the radio. Split now goes out as 0x1C through a new `pmr171_transact()`, which checks that the reply carries the same command and a good CRC; a missing or wrong reply fails the call.
2. `feat(guohetec): PMR-171 RFPOWER, S-meter, power meter and SWR levels`. Set RFPOWER with 0x28 (0-100); get RFPOWER returns the value the driver last set, since no command reads it back. RAWSTR, STRENGTH, RFPOWER_METER and SWR come from the meter command 0x2D: the S-meter (0-15) in receive, the power bar (0-127) in transmit, and the last TX reading of the lower meter for SWR (value x 4). RFPOWER_METER is the bar's share of full scale, because the reply doesn't say which power range the radio is in.
3. `feat(guohetec): PMR-171 TUNER function`. 0x21 with data 0 or 1 is a short press of the TUNE key, a toggle, and nothing reports the tuner's state, so the driver presses only when the state asked for differs from the one it last set, and get_func returns that state. The long press, which starts a tune, is never sent.

Testing: each commit builds with no warnings in `pmr171.c`, and `make -C tests check TESTS=testguohetec` passes on the last one. The driver was tested against the radio's CAT protocol: split on and off, RFPOWER set and read, the S-meter in receive, the power meter and SWR in transmit, and the tuner on and off, all through `rigctl`.

Still to test on a radio:
- split on and off, and transmit on the other VFO with split on;
- RFPOWER steps across the radio's power ranges;
- STRENGTH against the `str_cal` table on real signals;
- RFPOWER_METER and SWR while transmitting into an antenna;
- TUNER on and off, and the first set after open, when the driver doesn't know the tuner's state.

## For the coordinator (not part of the pull request)

- Push, once the radio run passes (the gh account is `picocryptfan`):
  `cd ~/Work/hamlib && gh repo fork Hamlib/Hamlib --clone=false --remote=false && git remote add fork https://github.com/picocryptfan/Hamlib.git && git push -u fork pmr171-levels`
  then `gh pr create --repo Hamlib/Hamlib --base master --head picocryptfan:pmr171-levels` with the text above.
- Hamlib's rules: `CONTRIBUTING.md` asks for a fork, a working branch, commits that compile without errors (and without warnings if possible), and review; `README.developer` §8.3.1 asks for a summary in each commit message, and §8.4 asks that each commit compile and that changes to `src/` or `include/hamlib` be discussed on the list first (none here: only `rigs/guohetec/pmr171.c` changes). No real name or sign-off is asked for, so the commits carry `trashphyer <trashphyer@pm.me>`. Commit subjects follow the `fix(guohetec):` / `feat(guohetec):` form of recent commits in `rigs/guohetec/`.
- Needs the owner: `README.developer` (line 601) "strongly recommend[s]" that LLM assistance be disclosed in commit messages. The commits don't say so, by our rule of no model names or trailers. A plain sentence in each body ("Written with LLM assistance, reviewed and tested by the author") names no model; adding it is an amend of the unpushed branch and the patch regenerated. The owner's call.
- Three commits, not two: the brief allowed reading "levels and tuner on their own" either way; levels and tuner as separate commits can be squashed before the push if wanted.
- The catsim 45/45 ran on `41e56c577`, not on these commits; the code differs by one doubled separator comment line. `~/Work/hamlib` is now on `pmr171-levels`, built (`make` rc 0) but not installed: `~/.local/hamlib-openpmr` still holds the `41e56c577` build. Rebuild and install it before the radio run if the run is to cover these commits exactly.
- Out of date: `docs/reports/hamlib-drv.md` line 46 names the local branch `openpmr-pmr171` and one local commit; the branch is still there, `pmr171-levels` is beside it.

Next: the coordinator's radio run with the patched `rigctl`, then the push above.
