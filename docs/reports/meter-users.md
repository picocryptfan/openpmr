# meter-users: which readers take the scaled forward watts (16 Dec 2026)

Brief `docs/briefs/meter-users.md`. Branch `meter-users`. Paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.

## How the scale reaches the readers
Setting 876 (`pmr171_meter_scale`, default 100 = x1) goes into `m->meter_scale` each reading (`g/pmr171_meters_glue.c:83`). There is one reading, no raw copy: `meters_power_scaled` (`fw/meters/meters.c`) builds `m->pwr` and `m->pwr_other`, and every reader below takes those. Before this job the scale was a dB offset applied before the stock's floors; it now applies after them (item 1).

## Readers and what each must take
| Reader | file:line (this branch) | Takes | Must take | State |
|---|---|---|---|---|
| Stock's no-carrier floor 0.05 W, reflected floor 0.02 W, SWR floor 0.08 W, share of forward off reflected | `fw/meters/meters.c` `meters_power_scaled` | was scaled | the stock's own watts | fixed, item 1 |
| Watt limit (`trip_fwd_w`) | `fw/meters/meters.c` `meters_feed_pwr_trip`, `g/pmr171_meters_glue.c:106`, `g/pmr171_txprotect_glue.c:73` | was scaled by setting 876 | 14.12 x the stock's watts, at any scale (the coordinator, 16 Dec, from stock-meter.md) | fixed, item 2 |
| SWR trip (`trip_swr`) | same lines | a ratio | x1's ratio | right once item 1 is in (it read 14 at noise counts, x23) |
| Shown watts: main view, top meter | `uhsdr/.../ui/ui_driver.c:5235`, `:5237` | scaled | scaled (real watts) | right |
| Shown SWR bar gate, UHSDR's 0.25 W | `ui_driver.c:5200` (`SWR_MIN_CALC_POWER`) | scaled | not decided here | listed for the tuner jobs |
| Link: METERS and TX_STATE frames | `g/pmr171_oproto_glue.c:1372`, `:1397-1398` | scaled | scaled | right |
| CAT PO bar | `g/pmr171_cat_glue.c:657` | scaled | scaled | right |
| CAT FT-817 TX status | `uhsdr/.../cat/cat_driver.c:1284`, `:1297` | scaled | scaled | right |
| Last key-up record (`pmr171_txlast`) | `g/pmr171_meters_glue.c:90-98` | scaled, with the scale saved | scaled | right |
| Shown SWR: the stock's x0.8 under 1.5 on band index 0-5 (`0x0805cb60`, stock-meter.md § 3) | `g/pmr171_meters_glue.c:102-105` | not applied: ours applies only the band's EEPROM SWR trim (`eepromcal_swr_trimmed`), shown only | shown only, never a trip | not in any trip (`trip_swr` is untrimmed); adding the x0.8 is not this job's |
| SWR sweep, 0.25 W floor (`SWS_MIN_CALC_W`, UHSDR's `SWR_MIN_CALC_POWER`) | `g/pmr171_meters_glue.c:107`, `fw/swrsweep/swrsweep.h:35` | scaled | not decided here | listed for the tuner jobs |
| Tuner, 0.25 W floor (`TUN_MIN_CALC_W`) | `g/pmr171_meters_glue.c:108`, `fw/tuner/tuner.c:120`, `:505` | scaled | not decided here | listed for the tuner jobs |
| FM power loop from 28 MHz | `g/pmr171_meters_glue.c:109`, `g/pmr171_txcarrier_glue.c:238` | scaled | one value at any scale: the stock's loop uses 14.12 x F too (stock-meter.md § 1) | left to `fm-10m`, per the brief; `m->pwr.fwd_x1_w` now holds F |
| UHSDR's own SWR path | `uhsdr/.../ui/radio_management.c:2539-2571` | n/a | n/a | not built on the PMR-171 (`#else` of `PMR171_BOARD`, `:2514`) |

## Items
1. d45791d4: `meters_power_scaled` runs the stock's floors and its share of forward on the stock's own watts, then multiplies forward and reflected by the scale (dBm + 10 log10 of it). The SWR and the no-carrier figures (0.01 W, 0.001 W) are not scaled. Why, from the stock's curve (`fw/meters/meters.c` `power_from_adc`, worked in Python from its coefficients): at x1 the 0.05 W and 0.08 W floors are ADC counts 63 and 118; scaled first at x23 both fell to count 15, next to the curve's zero (count 13-14), so forward 20 counts with reflected 20 read SWR 14 (the most) and counted toward the SWR trip. Test that failed before: `test_meter_floors` in `fw/test/test_meters.c` (6 failures on the old `meters.c`, 7713 readings at scales 50-5000 off x1's floors, the 20/20 case and the trip). Passes after.
   Cost: at x23 the meter shows 0.01 W below about 1.15 W real (the stock's count 63), and the SWR is not worked out below about 1.8 W real (count 118), as at x1 in counts. Whether the stock's own display does the same is job B's (`stock-meter`).

## Watt limit once a scale is set (for the owner, no change here)
The owner's meter, FM step 25 (`docs/reports/power-run-16dec.md`, via the coordinator): 14-27 W, over 21 W on 80, 60, 40 and 17 m. The limit is HF 21 W, on by default, a trip after 25 results over (tx-plan § 1). With the meter scaled to real watts it takes those readings, Since item 2 the limit takes 14.12 x F instead, so whether it acts at 21 W real depends on the ratio rows 5-9 measure. Row 10's call.

2. 21222622: the watt limit takes `fwd_x1_w` (the curve x the band's trim, after the stock's floors, no meter scale) x `METERS_LIMIT_X100` 1412, the larger of the two neighbours' trims as before. Setting 876 no longer moves it. Tests that failed before (on d45791d4): `test_meter_scale` and `test_meter_floors` watt-limit checks (6 failures: 23.0 W read at scale 2300, 0.65-65 W across scales 50-5000 where 18.37 is wanted). The earlier assertion "watt limit reads 23 W at scale 2300" was the brief's first rule; the coordinator's 16 Dec message replaced it, so it now wants 14.12 x 1 W.
   Not known: whether 14.12 matches real watts. The 15 Dec reading (about 1 W shown at x1 for 23-25 W real) would put the ratio near 23, so the 21 W limit would act near 34 W real; rows 5-9 settle it. V/UHF's factor is not known (V/UHF drive is refused today). Before this job, at the default x1 the limit read at most about 11.9 W and could not act.

## For the tuner jobs (no change here)
The 0.25 W floors in watts sit at count 338 at x1 and at count 19 at x23 once a scale is set (same curve). `TUN_MIN_CALC_W` (`fw/tuner/tuner.h:57`), `SWS_MIN_CALC_W` (`fw/swrsweep/swrsweep.h:35`), `SWR_MIN_CALC_POWER` (`uhsdr/.../ui/ui_driver.h:140`, used at `ui_driver.c:5200`).

## For fm-10m
The loop gets scaled watts (`g/pmr171_meters_glue.c:109`). The unscaled forward F is now `m->pwr.fwd_x1_w` (item 2); the stock's loop works on 14.12 x F (stock-meter.md § 1).

## Checks
- `meters` host test alone: ok, 0 failures, on 21222622; the new checks fail on master's `meters.c` (6) and on d45791d4's (6).
- `tools/capped.sh make -s -C firmware check test` on 21222622 (log `~/Work/pmr171-wt/meter-users-job/host-3.log`, pid 1774054): still running at hand-back, 0 FAIL lines so far, `meters: ok`; started before the coordinator's lock note, so not under the build lock. Its last line is not known yet.
- Merge of `origin/master` (f7723d59): 12 commits, docs only, no conflicts; host tests not run on it.
- Not run (out of calls): `tools/build-uhsdr.sh firmware-pmr171` (`uhsdr/mchf-eclipse/Makefile:367` builds `fw/meters/meters.c`) and `tools/txtick`. The glue reads only `m->pwr` and `trip_fwd_w`, unchanged in name and type.
- Earlier runs in this worktree: host-1 cut off by its own 280 s timeout and its leftover make stopped (group checked empty); host-2 on d45791d4 stopped for host-3.

## Defaults chosen
- `METERS_LIMIT_X100` 1412 for every model and band (the stock's HF factor); a board-table entry when V/UHF or another model's factor is found.
- The no-carrier figures (0.01 W, 0.001 W) and the SWR are never scaled.

## Fix round (review of #30 by aramder, 16 Dec 2026)
Merged `origin/master` first (5b3a064e, 115 commits, no conflicts). Code in 0ef5e8bb.
1. The watt limit reads the larger of 14.12 x F (`fwd_x1_w`) and the shown (scaled) watts, each the larger of the two trims, as power-watts.md section 2 designs it: a mis-set scale can make it act sooner, never later; NaN stays NaN. Tests at scales 50, 100, 230, 1411, 1412, 1413, 2300 and 5000 (`test_meter_floors`) and at 2300 (`test_meter_scale`): 4 checks fail with the limit at 14.12 x F alone, checked by putting the old line back.
2. The last key-up record gains `counts` (forward low 16, reflected high 16: the average ADC counts at the forward peak, before any floor), so a dead forward path (count near 0) tells apart from a weak one under 0.05 W. `meters_power_t` keeps `fwd_count`/`rev_count`. Record 15 words, magic "TXL2"; `run.py diag` reads 15 (`TXL_WORDS`) and still decodes a "TXL1" image without the counts. Tests: `test_txlast` (fails without the recording line), `test_diag_txlast` (fails without the counts text; also covers TXL1).
3. Review item 4: `meters.h` now says the scale comes after the floors. `loop_fwd_w` is #36's, not changed here.
4. Not changed (review items 2 and 3, follow-up): high reflected with forward under 0.05 W still reads SWR 1.0; V/UHF's factor is still not known (V/UHF drive is refused today).
Not run: `tools/build-uhsdr.sh` (nothing under `uhsdr/` changed; the record's size in the image does). Full host suite: started 06:51 UTC or just before as pid 2030548, log `build/fix-meter-users-tests.log`, waiting on the build lock (held by another job) when this was written; result not known.

## Next
Read the last line of `build/fix-meter-users-tests.log` (pid 2030548); run the firmware build on the PR head; rows 5-9 check 14.12 against the tuner's watts.
