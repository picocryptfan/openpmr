# relays-on: the tuner's relays driven in the normal image (17 Dec 2026)

Brief `~/.local/state/openpmr/briefs/relays-on.md` (tuner-gap J1, `docs/reports/tuner-gap.md` §4 on PR #111). Branch `relays-on`, stacked on `origin/tuner-relay-safe` (#104) at 19cca997.

Draft PR #113 (base `tuner-relay-safe`). Merges only after tuner-plan rows 1 and 2 pass on the radio and #104 is in.

## Done
1. **The flag** (c1fa0884): `tools/build-uhsdr.sh firmware-pmr171` builds with `-DPMR171_TUNER_RELAYS`, and its `boolscan` takes the same flags. The hold in `pmr171_tuner_glue.c` stays as code; its comment now says which build sets the flag. The receive-only image (`-DPMR171_RX_ONLY`, driver compiled out), the boot image and panelsim keep the hold, so panelsim's T scene 1 (no exp 5 or 6 write while held) still tests the hold.
2. What the flag turns on, from the code: `TUN_RELAYS_ON` 1 (long TUNE may start a tune, `tun_key_in_t.allowed`; the auto trigger sets `auto_pend`, G:434; the recall wait in `Pmr171Tuner_KeyGate`); the relay driver `rly_step` with #104's no-expander give-up; and `Pmr171Tuner_SourceCode`, which then latches group 0 codes 6 then 4 at each HF key-up (`txswitch.c` 316, `PMR171_TUNER_SOURCE` 1 by default). That last one is the exp 5/6 strobe the glue's comment ties to the SWD check: rows 1 and 2 must cover it.

Default chosen: the flag in the build script, not a removed hold in the glue (the brief allowed either), so panelsim and the other images keep testing the held path.

## Tests on c1fa0884 (host, `firmware/`)
test_tuner 1048 checks, 0 failed; test_tune ok; test_txprotect ok; test_pttwait 0 failed. None of these compiles the glue; they test the tuner code the glue calls, `allowed` = 1 included (test_tuner 434, 740).

## Not done, owed
- Host tests through the glue with the relays on (the key texts on screen and in the record, the auto trigger starting a tune, a relay-write failure ending in bypass): the glue is compiled on the host only by panelsim, without the flag. It needs a panelsim build with `-DPMR171_TUNER_RELAYS` (`tools/panelsim/mainbuild.py` DEFS) and a relays-on T scene in `sim_main.c`. Not written: a merge check ran (5 processes at 11:02 UTC), so panelsim could not run, and the call budget was short.
- "Row 567" in the brief: not found in `firmware/tuner/*.c` or tuner-gap.md on this branch; the auto trigger is G:430-434 here. Which file it names is not known.
- The `firmware-pmr171` build and its bank 1 room: see Next.

## Next
Start `tools/build-uhsdr.sh firmware-pmr171` when no merge check runs (log under `~/.cache/openpmr-jobs/relays-on/`), note bank 1 room; then the panelsim relays-on scene above.

## Round 2 (relays-on-2, 17 Dec 2026)
Brief `~/.local/state/openpmr/briefs/relays-on-2.md`.
- 377ac925, 0e981736: panelsim builds a second elf with `-DPMR171_TUNER_RELAYS` (`mainbuild.build(relays=True)`, only the glue, `sim_main.c` and `stubs.c` rebuilt); `check.py` runs `RELAY_SCENES` on it. Normal elf and `tunoff` keep the hold.
- Scenes, each failing when its behaviour is undone: `rlykeys` (short TUNE on and off texts, long TUNE "start" text, "Setting relays", relay writes, a press stops it); `rlyauto` (Auto tune at SWR 2.0, a TX reading of SWR about 3.4, back in receive the tick says "Auto tune, lowest power: TUNE stops" and a tune is pending); `rlyfail` (every bus write fails: status "Relay fault: bypass", then "Relay fault: off", no write after that, long TUNE then says "Tune: tuner relays failed"); `rlywait` (gate GO when settled, WAIT while the tune's relays move, GO again after they settle); `rlystrobe` (txswitch.c's HF key-up strobes code 5, its unkey 6 then 4; `Pmr171Tuner_SourceCode` 6 and 4 log "64" through the glue's latch).
- Brief and code differ: codes 6 then 4 (txswitch.c 316) are the HF unkey's, not the key-up's; the key-up strobes `tuner_tx` (5 on HF). Both are in `rlystrobe`.
- Finding: nothing makes a `TXSW_OP_TUNER` op (only the enum in txswitch.h), so `Pmr171Tuner_SourceCode` is never called in the firmware; the strobe goes out through txswitch.c's own `TXSW_OP_EXP` ops, which `PMR171_TUNER_RELAYS` does not gate (`PMR171_TUNER_SOURCE` 1). Round 1's line that the flag turns on the key-up strobe does not match the code.
- Possible finding, not run: in `Pmr171Tuner_Tick` a relay failure during `pend_start` sets the "Tuner relay failed: bypass" text, then the pend branch overwrites it with "Tune stopped" in the same tick (glue 332-344). `rlyfail` logs what was said.
- Not covered: the key texts drawn on screen through the uikeys notice (`st.msg`); the scenes check the glue's returned texts and the status text, not the drawn notice.
- Tests: compile of the glue, `sim_main.c` and `stubs.c` with and without the flag, no warning (0e981736). Panelsim not run: a merge check ran (12:16 to at least 12:21 UTC). test_tuner and test_pttwait not run (no change to their code since round 1's pass on c1fa0884).

## Next (round 2)
When `pgrep -f tools/merge-check.sh` is empty: `cd ~/Work/pmr171-wt/relays-on && timeout 1500 python3 -I ~/.cache/openpmr-jobs/relays-on-2/run-scenes.py $PWD` (builds both elfs, runs tun* and rly* scenes only), fix what fails, then post the results on #113.

## Round 3 (relays-on-3, 17 Dec 2026)
Brief `~/.local/state/openpmr/briefs/relays-on-3.md`.
- Cause of the five relay scenes' crash (4661789e): the sim, not the firmware. The scenes set `pmr171_expanders.started` (sim_main.c 1391) but left `pmr171_expanders.bus` NULL; the glue's `latch` (pmr171_tuner_glue.c 106) calls `pmr171_expanders.bus->delay` in its strobe wait: SIGSEGV there, from `rly_step` (157) in `Pmr171Tuner_Tick` (331), read from the qemu core with gdb. In the firmware `expander_start_ms` (firmware/expander/expander.c 167) sets `bus` to `pmr171_i2c`, which has a delay, before any `started` bit, so no firmware fix and no host test.
- 9fc021fd: panelsim's stubs give `pmr171_expanders` a bus with an empty delay, as the firmware's has one.
- Scenes on 9fc021fd (`run-scenes.py`): tunoff, tunon, tunmatch, tunfail, rlykeys, rlyauto, rlyfail, rlywait, rlystrobe all pass; scenes failed 0.
- Each relay scene fails with its behaviour undone in the glue (`~/.cache/openpmr-jobs/relays-on-3/undo.py`, the glue restored after): rlykeys ("Setting relays" status removed: rlykeystart), rlyauto (auto pend skipped: rlyautotune), rlyfail (the refuse on failed relays skipped: rlyfailrefuse), rlywait (the gate told the relays are quiet: rlywaitmove, rlywaitgo), rlystrobe (`Pmr171Tuner_SourceCode` without its latch: rlystrobeglue).
- Confirmed: the "Tune stopped" over "bypass" bug. rlyfail logs said 'Tune stopped; Tuner relays failed: off; ': "Tuner relay failed: bypass" is set at glue 334 and overwritten by "Tune stopped" at 343 in the same tick, so it is never said (the status text still shows "Relay fault: bypass"). Not fixed: outside this brief.

## Next (round 3)
The coordinator: decide on the lost "Tuner relay failed: bypass" text (glue 332-344), a firmware fix with a host test; then the merge check.
