# hamlib-drv: Hamlib's PMR-171 driver made whole for OpenPMR

Job of 21 Dec 2026, branch `hamlib-drv`. Brief: `hamlib-drv` (coordinator's brief folder). No radio.

## Done

- Firmware 0x2D: already answered. The brief says `.fill_meter = NULL` needs filling; the code answers 0x2D anyway: with `fill_meter` NULL the dispatcher (`firmware/cat/cat_dispatch.c`, `case CAT_METER`) replies with 0x0B's d22, d23 from `fill_status`, and `firmware/test/test_cat.c` `t_replies` checks both bytes (0x85, 0x47). No firmware change, so no firmware build was owed.
- Hamlib driver (`tools/hamlib/pmr171-levels.patch`, against Hamlib master `814b01163`): set RFPOWER (0x28), get RFPOWER (the driver's own record), get RAWSTR, STRENGTH, RFPOWER_METER and SWR (0x2D), set and get TUNER (0x21), split on 0x1C. How each maps: `docs/hamlib.md`.
- Split fix: Hamlib sent `A5 A5 A5 A5 04 07 1C ..`, a PTT command (0x07) with 0x1C as its data. Hamlib master still has it (checked at `814b01163`). The patch sends 0x1C with data 1 or 0 and fails the call when no echo comes back.
- `7b71d0d27` (status frame length): on master, and the patch is made on master, so it is in.
- catsim and `hamlib.sh` (commit b540fbfa): catsim logs level commands (`LEVEL 28 50`) and gives TX meters in 0x0B (power bar 32, SWR x 4 = 6); `hamlib.sh` takes `RIGCTL`, and when that rigctl's `-u` lists RFPOWER_METER it checks split on 0x1C and runs level and tuner rows. With 4.7.2 it runs the 33 rows as before.

## Defaults chosen

- RFPOWER: Hamlib 0-1 x 100, rounded, clamped 0-100. Get before any set: `-RIG_ENAVAIL` (no command reads it back).
- STRENGTH and RAWSTR in TX: S0, since d22 carries the power bar then.
- RFPOWER_METER: bar / 127; watts are not given because the power range is on no reply.
- SWR: d23 low 6 bits / 4; `-RIG_ENAVAIL` when the TX meter kind (d23 bits 6-7) is not SWR.
- TUNER: one short press (0x21 data 0 or 1) only when the state asked for differs from the driver's record; the long press (2), which keys a tune, is never sent.

## Findings for the coordinator

1. 0x21 is a toggle, not an on/off: `cat_ctl_map` sends data 0 and 1 both as a short TUNE press (`Pmr171Tuner_Key(0)`), which flips the tuner, and no reply carries the tuner's state. A true set and read needs a firmware choice: 0x21 0 off, 1 on, plus a status bit. What the stock PC software sends on 0x21 is not known, so the change could alter how it behaves; not made here.
2. SWR wraps at 16: `cat_status_live` keeps `btm & 0x3F` with btm = SWR x 4 (`ui_driver.c`), so an SWR of 16 or more reads low. The stock caps SWR at 14, so it never wraps there; ours: whether `swrm.vswr` can pass 15.75 was not checked. A clamp to 63 would fix it.
3. Watts: 0x2D gives the power bar but not the power range (0x2C), so no client can turn it into watts.

## Tests

- `make -C firmware hamlib`, system rigctl 4.7.2, on b540fbfa: 33 passed, 0 failed, of 33 (6 answers differ from the radio, the 5 modes sent as 0xFF and ptt-outside, as before).
- The patched `pmr171.c` compiled alone (`make rigs/guohetec/libhamlib_guohetec_la-pmr171.lo` in `~/Work/hamlib`, configured with `--prefix=$HOME/.local/hamlib-openpmr`): no errors, no warnings. A first try failed on `LVL_RFPOWER` undeclared; the patch includes `idx_builtin.h` for it.
- The coordinator then built and installed Hamlib master with the patch (`rigctl --version`: 5.0.0~git, SHA=41e56c577) in `~/.local/hamlib-openpmr`. Its check gave 1 passed, 44 failed, of 45: every row after the first "rigctl 0, events: " (fixed below, hamlib-drv-2).
- On dd587f0a (21 Dec, 12:51 UTC): patched rigctl 5.0.0~git, 45 passed, 0 failed, of 45 (20 answers differ); system rigctl 4.7.2, 33 passed, 0 failed, of 33 (6 differ, as before).

## hamlib-drv-2: why catsim saw nothing (dd587f0a)

1. Cause, from the evidence (`.trace` of every failing row): `serial_open: Unable to open /dev/pts/2 - Device or resource busy`, four tries, then `rig_open ... returning2(-6)`. Hamlib master sets `TIOCEXCL` on the port after opening it (`src/serial.c:353`, commit 4b39d3cd6, 7 Sep 2026; not in tag 4.7.2 nor branch `Hamlib-4.7`). catsim keeps the pty's slave open between runs (`catsim.c`, so no hangup), so the exclusive flag outlives the first rigctl and every later open fails with EBUSY. The first row passed because the flag was not yet set.
2. Not the cause: `hamlib.sh` uses `$RIGCTL` for every run (lines 12, 48, 86); model 40001 is still the PMR-171 in 5.0 (trace: `rig_model=GUOHETEC PMR-171 20261221.0`); the driver's open sends nothing catsim can't answer (the passing first row and all 45 rows now).
3. Fix: catsim clears the flag (`ioctl(slave, TIOCNXCL)`) on each pass of its loop, at most 100 ms apart; Hamlib retries a failed open every 500 ms. Real ports are unaffected: this is catsim only.
4. Second failure, then: `meters-tx` keyed at 14080000, not 14074000: `split-freq` and `split-mode` leave split on, so the radio keys on VFO B. The row was never run before (4.7.2 skips the level rows). The row now sends `S 0 VFOA` first; its assertion is unchanged. The coordinator may prefer another fix (split-off at the end of the split rows).
5. rigctl exits 0 when its open fails (`rigctl 0` with `returning2(-6)`), so a row's exit code does not catch an open failure; the event check did.
6. The 20 answers that differ with 5.0.0~git (recorded, not failed): 12 mode rows, where 5.0 answers the passband (`USB|2200`, not `USB|0`), and PKTLSB, PSK, PSKR read `USB` from the radio where 4.7.2 gave its cache; 7 level rows, where 5.0 prints `0`, `0.5`, `1.5` for `0.000000`, `0.500000`, `1.500000`; and ptt-outside, as with 4.7.2.
7. Which branch: the patch stays on master. Hamlib's `CONTRIBUTING.md` (PR review) says pull requests are merged into master; `README.developer` §1.1.3 says patches against a stable release can be taken and merged into master as well. The patch does not need 4.7.x to be checked here: it passes against master now.

## Dependencies, permissions

None added to the repository. Hamlib is cloned at `~/Work/hamlib` (master `814b01163`, local branches `openpmr-pmr171` (one commit, 41e56c577) and `pmr171-levels` (three commits, 6e2775a44, 5a6e2db67, c62b57a99, the ones to send; see `hamlib-upstream.md`), nothing pushed anywhere), built and installed to `~/.local/hamlib-openpmr` by the coordinator (`builds-7.sh`).

## Next

Both checks pass on dd587f0a. Next: the coordinator reviews #217 (the catsim fix and the meters-tx row with it) and decides whether the expected answers should follow 5.0's (item 6 above); then sends the patch upstream as the owner allowed.
