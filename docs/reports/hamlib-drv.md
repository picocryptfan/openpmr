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
- Not run: the full Hamlib build and install, and `hamlib.sh` with the patched rigctl (the new rows). Merge check `check-205` was running, with 3 more queued (`mcq-status.txt`, 07:22 UTC), and the brief holds a Hamlib build while one runs. So the new rows' expected answers are written from the code, not from a run.

## Dependencies, permissions

None added to the repository. Hamlib is cloned at `~/Work/hamlib` (master `814b01163`, local branch `openpmr-pmr171`, one local commit, nothing pushed anywhere) and configured, not built.

## Next

When no merge check runs: `cd ~/Work/hamlib && make -j4 && make install` (installs to `~/.local/hamlib-openpmr` only), then `cd <worktree> && RIGCTL=$HOME/.local/hamlib-openpmr/bin/rigctl make -C firmware hamlib`, fix any row whose answer or event differs, and add the counts here.
