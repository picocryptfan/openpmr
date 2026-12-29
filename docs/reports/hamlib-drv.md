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

## hamlib-drv-5: brought up to master (28 Dec 2026)

- Merge f098f0732: 3,722 commits of master, two conflicts (`catsim.c`, `hamlib.sh`), both sides' work kept.
- What this branch adds to master: `docs/hamlib.md`, this report, `hamlib-upstream.md`, `tools/hamlib/pmr171-levels.patch`, and in `tools/catsim` the level log, TX meters, stock mode, late key-up and the patched driver's rows. The tuner status bit and the 0xF0 identity reply are already on master. `firmware/` and `uhsdr/` are the same as master.
- Refused key-up, mended (90d70d5f3): the patch in the repository took a refused PTT for TX. Hamlib commit `ed834ba85` (23 Dec) fixed that but was not in the patch file; it is now.
- Late key-up, mended (be927a18c, Hamlib commit `142a16888`): master's tuner can hold an HF key-up for up to 630 ms (`tun_key_wait_ms`), and `ed834ba85` gave up at 500 ms and sent PTT off. The driver now waits 1 s, a figure chosen here. How long a key-up takes on the radio was not measured.
- Docs (ebe91f7f2, 6f35c0442): RFPOWER 1 is step 25 of the 30 there are now, or 20 W with "100 % means 20 W" on; Bluetooth CAT asks on the radio first; one CW, read back as CWR; the app's rigctld server.
- Still fits: the mode numbers, 2 m and 70 cm key-ups (new rows, both rigctls). Finding 2 above can't happen: the radio's SWR stops at 14 (`swr_max`), 56 of the 63 the byte holds.
- Not mended: the driver's TX range table says 5 W at most on every band, which a program may show or use. The split and tuner commands were not run on a radio in this job.

Tests on 6f35c0442:
- System rigctl 4.7.2: 38 passed, 0 failed, of 38.
- Patched rigctl in `~/.local/hamlib-openpmr`, built from `142a16888` on 28 Dec 2026: 66 passed, 0 failed, of 66, `ptt-refused`, `ptt-refused-vu` and `ptt-late` among them. The build before both mends (`08f351a5d`) failed those three.
- `catsim` itself, polled by a script as the new driver does: a late key-up reads TX after 647 ms, and a 0.5 s wait ends it before TX.
- `test_cat` passes, and so do 16 other host tests that use `firmware/cat/` (run on ebe91f7f2; the same firmware code).

For the TX review: nothing changes on the radio's side for PTT, split or TUNER. In the driver, PTT on is followed by status reads, and by a PTT off if the radio is still in receive after 1 s. An operator who presses the mic's PTT between the last read and that off could be unkeyed by it.

## Next

1. Done: the driver is built, installed and run (66 of 66), and `tools/usbctl/usbctl.py` accepts it (its 959 tests pass).
