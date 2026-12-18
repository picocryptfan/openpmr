# Report: meter-followup (16 Dec 2026)

Follow-up to the review of PR #30 (aramder's items 2 and 3, left open by the fix round). Branch `meter-followup`, stacked on `meter-users` (c3afc6b3): it holds #30 until #30 merges.

## Items

1. Item 2, high reflected under the 0.05 W forward floor (b3e722b3). Checked in `firmware/meters/meters.c`: with forward under 0.05 W the SWR was forced to 1.0 whatever reflected read, and since the floors come before the meter scale, on scaled radios too. Now, with no forward, reflected at 0.08 W or more (the stock's watts, before the scale) reads `swr_max` (14.0), as reflected at or above forward already does; under 0.08 W it stays 1.0. The SWR trip then counts it as over. Test: `test_followup` in `test_meters` (counts 0/400 at scales 100 and 2300, 0/30, 0/0, and the trip through `meters_feed_pwr_trip` and `meters_swr_trip`): 3 checks fail with the old line.
2. Item 3, the V/UHF factor (b3e722b3). Checked: 14.12 is the stock's HF 20 W range factor (`docs/reports/stock-meter.md`); the stock's V/UHF number uses its own k (100 or 200 by band index, x 30 / 34 or x 4k x 20 / 34 by range), with roles inferred and not traced, so V/UHF's factor is not known. Fix: the factor moves into the model table, `meters_board_t.limit_x100[2]` (HF, V/UHF), PMR-171 `{ 1412, 0 }`; 0 means not known, and the limit then reads NaN, which the watt trip counts as over. `meters_t.vu` picks the entry; the glue sets it from the TX dial against `txpr_board(...)->vu_from_hz`, the same bound the watt limit's HF/V/UHF settings use. V/UHF drive is refused today (refusal 59), so nothing changes on the air now; if that refusal is lifted before a factor is measured, the watt limit stops a V/UHF key-up instead of reading 14.12 x F. Test: `test_followup`: the V/UHF check fails with the old fixed factor (reads 15.61 W, want NaN).

## Test needing the coordinator

- `test_meters` line 404 ("no forward": counts 0/1000, about 1.1 W reflected) asserts the old rule, SWR 1.0. Item 2 changes that by design, so it now fails (reads 14.0). Not changed here (job rules: a test that looks wrong is left to the coordinator): its expected SWR should become `b->swr_max`, the case item 2 is about.

## Defaults chosen

- The fault threshold is 0.08 W reflected, the stock's own floor at which forward counts as a carrier for the SWR. Not measured on a radio.
- "Not known" fails safe (NaN, over), not "shown watts only": at the default meter scale x1 the shown watts read about 1/14 to 1/23 of real, so the limit would not act.

## Tests (b3e722b3)

- `test_meters`: 1 failure, line 404 above (expected); every new check passes. `test_txprotect`: 0 failed.
- Without each fix (scratch builds of `meters.c` with the old line): item 2, 3 failures; item 3, 1 failure.
- `tools/build-uhsdr.sh firmware-pmr171`: see Build.

## Build

- `firmware-pmr171` on b3e722b3: bool order negative test ok: finds uhsdr_board.h after <stdbool.h> bool order check: 201 PMR-171 files, 0 failing 

## Flash

- Corrected (the line pushed in 5cbfb2aa compared the wrong images): `arm-none-eabi-size -A` on `build/uhsdr/fw-i40h7.elf` reads .text 484908 and .data 3236 both in this worktree (b3e722b3) and in the `meter-users` worktree; 0 bytes added on that reading. Whether the `meter-users` image was built from c3afc6b3 is not known; a build of c3afc6b3 would settle it.

## Docs out of date

- `docs/reports/power-watts.md` and `tx-plan.md` say the watt limit reads 14.12 x F on every band: on V/UHF it now reads NaN until a factor is measured.

## Round 2: fix-67-1 (aramder's review of aa2f05b8 on #67)

1. Blocking, false SWR trip with no RF (6b3fb57d). The no-forward fault rule tested `rev_w`, which has the coupling factor in it: both detectors at 62 counts read 0.081 W reflected at coupling 121 and 14.0 SWR from there to 150. It now tests reflected before the coupling factor (`METERS_REV_FAULT_W`, 0.08 W on the raw curve). Test: `test_fix67` 62/62 at couplings 100 to 150 reads 1.0, and 20000 feeds at 62/62, coupling 150 (4000 reads) give no trip at an SWR limit of 2; on aa2f05b8's `meters.c` 30 of those checks fail and the gap gives 3976 trips.
2. The kept SWR (6b3fb57d). `meters_power_t.swr_fault` marks an SWR set by the fault rule; between the 0.05 and 0.08 W forward floors that one is not kept but reads 1.0, as #30 reads. A kept SWR from a real reading is still kept (the stock's rule). Test: one fault read, then steady 80/20 counts read 1.0, directly and through `meters_feed_pwr_trip`; fails on aa2f05b8 (14.0).
3. Minor (6b3fb57d): `pmr171_meters_glue.c` checks `txpr_board(...)` for NULL, as `Pmr171TxProtect_Band()` does. Threshold pinned: no forward and 100 counts reflected (0.069 W, between 0.04 and 0.08) reads 1.0, 125 counts (0.085 W) reads 14.0; with the floor at 0.04 the test fails (53 failures).
- Default chosen: a model with no txprotect row sets `vu`, so the watt limit reads NaN (counted as over), the side item 3 of round 1 took for "not known". Compile-checked by the firmware build only; no host test covers the glue.
- Stack: #30 (`meter-users`) is open. `origin/master` (71 commits ahead) merges into `meter-users` cleanly but not into this branch: one conflict, the PMR-171 row in `meters.c` (master's #48 dropped the two temperature fields, this branch added `limit_x100`). Not merged, as the brief says while #30 is open; the resolution is master's row plus `{ METERS_LIMIT_X100, 0 }`.
- Tests on 6b3fb57d: `test_meters` 0 failures, `test_txprotect` 0 failed.
- Build: `tools/build-uhsdr.sh firmware-pmr171` on 6b3fb57d: the first run failed at the link, `lto-wrapper: fatal error: write: Disk quota exceeded` (`/tmp` is a tmpfs with `usrquota`, about 5 GB of it in use by others); rerun with `TMPDIR` on /home: rc=0, errors 0, warnings 36, but **layout FAIL**: bank 1 852036 B used, 65468 B free, 68 B under the 65536 B margin. Whether aa2f05b8 passed it is not known (its build line above has no layout figure); a build of aa2f05b8 would settle it. The fix's second `power_from_adc()` call adds a `log10f` and a `powf`; a smaller form compares `rev_dbm - c` with 19.03 dBm (0.08 W) instead, not made (call budget).

## Next

- Round 2: bank 1 is 68 B under its margin on 6b3fb57d: build aa2f05b8 to see whether this round did it, then the dBm form above and a rebuild. The review of 6b3fb57d; then merge `origin/master` once #30 merges (the one-line conflict above).

- Coordinator: change line 404's expected SWR, or say why not. Measure V/UHF's factor (a tuner or wattmeter reading against `F`) before V/UHF drive is enabled.
