# pa-safety: keeping the PA from overheating or over-driving, and a safe way to find the real power limit (16 Dec 2026)
Brief `docs/briefs/pa-safety.md`. Static only: reports and code read; no radio, no build, no code change. Branch `pa-safety` from `9624fe38`; `origin/master` merged at `70753245` (2 commits, no conflicts; it brought the CW figures at step 25). `stock-meter.md` read from its own worktree (not merged yet). Paths: `tp.c`/`tp.h` = `firmware/txprotect/txprotect.[ch]`, `tpg.c` = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c`, `uc.c` = `uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c`; lines at this branch. "Choice" marks a value I picked, for the owner to confirm. "UP" marks what rests on parts not confirmed on this unit (rows 49-53 of `docs/hardware-unknowns.md`).

## 1. What protects the PA today
| Guard | Threshold | Reading | Code | Seen on the radio |
|---|---|---|---|---|
| SWR trip | VSWR-THRESHOLD 2-10, default 3; 25 results in a row over; NaN counts as over | our SWR, detectors on PC3_C and PF9 | `uc.c:379`, `tp.h:25-30`, `tp.c:19-20`, `:126-131` | yes: 60 m at SWR 4, it tripped quickly (`power-run-16dec.md`) |
| SWR and clock watchdogs | keyed: no SWR result for 250 ms, or the audio clock still for 100 ms | the same | `tp.h:32-33`, `tp.c:114-121` | not seen |
| Watt limit | on by default; HF 21 W, VHF/UHF 6 W (1-50 W); 25 results in a row over; 6 m counts as HF | our forward watts | `tp.h:35-38`, `uc.c:622-624`, `tp.c:136-147` | not seen, and it can't act yet: at the meter's default scale 23-25 W reads about 1 W (`tx-meter.md` § Cause) |
| PA temperature | refuses a key-up from 71 °C, clears at 64; unknown or outside -40 to 125 °C refuses; over 70 while keyed drops to step 1 until unkey, never unkeys | 10 kohm NTC, B 3435, on PB0 (`adc-meters.md`) | `tp.c:19-20`, `:89-99`, `:158-164`, `:172-173`; `tpg.c:172-176` | not seen; the keyed peak goes to `pmr171_txlast`, not recorded on 16 Dec |
| Supply | refuses a key-up at or under 5.50 V (clear 5.52), from 18.01 V HF or 17.51 V VHF/UHF; key-up only, nothing while keyed | battery input PA6, 21:1 divider | `tp.c:19-20`, `:101-111`, `:174-176` | not seen |
| TX timer | 40-60 s or OFF (61), default 60; keyed time at every step; unkeys | a clock | `uc.c:621`, `tp.h:27-29`, `tp.c:149-156` | not seen (tx-plan row 18) |
| Drive caps | I/Q factor f at most 0.55 (the stock's); DAC1 values at most 250 | none: ceilings | `firmware/eepromcal/eepromcal.h:261`; `pa-study.md` §1 | step 25 gives 14-27 W FM: they bound drive, not watts |
| VHF/UHF TX | refused by design | none | `firmware/txswitch/txswitch.c:36` | the owner, 10 Dec: no V/UHF power |
| The stock's over-power cut `0x080483c0` | not copied | none | no match in `firmware/` or `drivers/pmr171/` | not applicable |

- Every trip runs one stop (`tpg.c:97-106`): both DAC1 channels to 0 (`uhsdr/mchf-eclipse/hardware/uhsdr_board.c:775-776`), the TX path off, expander 2 bits 3-4 to their receive level, PB1 and PA9 low (`pmr171_txswitch_glue.c:182-189`), then unkey. PTT must be released to key again.
- The SWR shown uses the stock's "reflected less 0.1 x forward" rule (`stock-meter.md` §3, `firmware/meters/meters.c` `meters_power`). So a threshold of 3 acts at a real SWR of about 3.9, and 2 at about 2.7 (arithmetic, assuming the reflected coupling is right; 6 m's is UHSDR's default). The 60 m trip at the owner's 4 fits.
- The stock's cut (`stock-meter.md` §1, read in code): HF, 20 W range, keyed, when 14.12 x F passes 30 W and byte `ts+0x1af` is set, it lowers the value at `0x24017014+0x30` by 3 per result (back to 100 out of TX), by 1 on band index 10 above 12 W, and re-runs the HF DAC1 channel 2 routine `0x08045f54`. `pa-study.md` §1 names that address g, the multiplier of channel 2 ("PRE PA Bias"), so the cut lowers channel 2 (inferred from the two reports). Channel 2's role at the PA is row 50 (UP), and pa-study found HF watts set by f, not by the DACs, so copying the cut is not known to lower the watts. Never seen acting: the stock's meter at full power was never read. Our watt limit, once the meter is scaled, is the guard to keep.

## 2. What is missing
| Gap | Why it matters | What it needs |
|---|---|---|
| A true forward reading | the watt limit, any drive cap and §3 all read it | the meter's scale (setting 876) from the owner's meter: tx-plan rows 1, 5-9, after `meter-users` |
| A per-band drive cap from a measured table | step 25 gives 14-27 W FM (80 m 27 W, past the stock's 20 W range) and 4-22 W CW | §3 A's table, held per band in a table keyed by model id and variant, as the filters are. The owner said no to a 20 W cap for now, so its values come from §3 |
| A temperature derating | today one step: over 70 °C keyed, step 1. The NTC's place against the finals is not known, so it may lag the die (UP, row 52) | §3 B's heat rise against watts |
| A duty-cycle limit | the timer bounds one key-up and can be OFF; nothing bounds key-ups back to back. FT8 keys about 12.6 s in every other 15 s slot; a digital or ARQ session can run for minutes | §3 B's rise and fall rates; then a heat budget that lowers the cap or refuses a key-up |
| A supply-current limit | the radio can't sense current: the stock reads six ADC inputs, none a current (`adc-meters.md`, high); no shunt or sense chip found at the DC input in another unit's photos (row 53, not proof) | hardware the board isn't known to have. Keyed against unkeyed battery voltage shows sag, not amps (the source's resistance isn't known). During §3: the owner's supply meter, if they have one |
| Keyed supply voltage on record | the PA's watts and current follow it; `pmr171_txlast` holds none (`tx-meter.md`: 14 words) | a word or two in the record (job 3) |
| An over-drive check | watts that stop rising with drive add heat and splatter; what lies past f 0.55 is not known (`pa-study.md` §4) | the scaled meter; then watts against the step, in job 8 |
| The PA parts on this unit | 27 W on 80 m from one RD06HHF1 at its 55 % minimum and 13.8 V needs 3.6 A against its 3 A maximum, and dissipates about 22 W (arithmetic, not a measurement). With a push-pull RD15HVF1 pair as the HF final and the RD06HHF1 as its driver (a collaborator's unit, microscope photos, 16 Dec 2026; `board-photos-cam.md:21`: "two HF finals", unit not identified) it is within ratings | the parts: known from the photos we have (row 49, closed for HF 21 Dec 2026); row 51's drain feed |

## 3. Finding the real power limit, with the owner at the radio
Before any key-up: the meter scaled and checked (job 2, row 9 within 10 %); the HF watt limit at 28 W, 1 W over the highest seen (choice); the TX timer at 40 s; FAN-EN-TEMP 30, so the fan runs at every step (choice; set back after); job 3's build if done. Each key-up needs the owner there and their OK. The owner's antenna through the tuner (there is no dummy load). Nothing outside the ham bands. VHF/UHF waits (it is refused by design).

A. The step table, one band at a time
1. Bands: 40 m first (most readings: the stock's 21 W, ours 23-25 W), then 20, 17, 10, 12 and 160 m, 80 m last (27 W, the highest). 60 m (SWR 4), 30 m and 15 m (the tuner couldn't tune) wait until the antenna is matched there.
2. Tune at the lowest step that gives the tuner its 5 W, then check on the owner's meter that the match holds at step 1.
3. FM (a steady carrier: the most heat per step, as CW key-down and the digital modes), steps from 1 up, 5 s key-down each (choice). 40 m: every step 1-25. Other bands: 1, 5, 10, 15, 20, 25, then every step around a jump (choice).
4. Per step, into its own row file: the owner's watts and SWR; `run.py diag` (peak forward and reflected, peak SWR, step, DAC1 x2, factor, trim and scale, PA temperature at key-up, peak and unkey, trips); supply voltage before and keyed (keyed only with job 3); supply current in receive and keyed, if the owner's supply shows it.
5. Cool-down: until the PA temperature is back within 2 °C of the band's first reading, and at least 30 s (choice).

B. The heat run, after A on 40 m
6. At the highest step that passed A: one key-down to the timer (40 s), cool-down, then 15 s on and 15 s off (close to FT8's pattern) for up to 5 minutes (choice), the PA temperature after each key-up. This gives job 8 its rise and fall rates.

Stop rules (any one ends that band; the step that met it is not keyed again):
- SWR: the owner's or our peak SWR up 0.3 on the band's step 1, or above 2.0 on the owner's meter (choice; well under the trip's real 3.9).
- PA temperature: a peak of 60 °C (choice: 10 under the stock's 70, because the NTC's place is not known, UP row 52), or a rise per key-up more than twice the step before's.
- Watts: past the run's 28 W; or less than 7 % (0.3 dB) above the step before on two steps in a row (choice). Those steps add heat, not power: the owner's "useless steps".
- Current, if readable: keyed less receive current past 3 A (the RD06HHF1's maximum, UP row 49); or V x (I keyed - I receive) - P out past (150 - T) / 4.5 x 0.5 W, T the PA temperature read (one RD06HHF1: 150 °C channel, 4.5 °C/W, halved for the unknown NTC-to-case gap; choice, UP rows 49 and 52), about 12 W at 40 °C. With no current reading this rule can't run, and the row file says so.
- Supply: keyed voltage under the manual's 9 V (UP row 51).
- Any trip, any unknown reading (`0x8000` in the record), a smell or a sound, or the owner's word.
- Not in this procedure: past 27 W, f past 0.55, or a DAC value past the stock's. That waits for rows 49 and 51 on this unit.

## 4. Jobs to build it, best first
1. `meter-users` (running; Opus high, about 35): which readers take the scaled watts. The watt limit must; the FM loop from 28 MHz must not (tx-plan §3 A).
2. The meter's scale (the owner at the radio, the coordinator's runner, no code): tx-plan rows 1, 5-9 set setting 876 from the owner's meter; row 10 shows the watt limit trip at 10 W. It comes first, as the owner asked: every later row reads the meter.
3. `pa-record` (Opus high, about 30): keyed supply voltage (at key-up and lowest while keyed) in `pmr171_txlast` and `run.py diag`; check whether `test_diag_txlast` still fails (it failed at `bb21f7d4`, `tx-meter.md` § PA heat). Can run beside 2.
4. The step table (the owner at the radio; Sonnet runner, one call per band): §3 A.
5. The step job (Opus high, about 40): drop the steps §3 A shows useless, and hold each band's top step in a table keyed by model id and variant. Needs 4; the owner picks the steps.
6. Done: the PA parts are known from the photos we have (row 49: an RD06HHF1 driving a push-pull RD15HVF1 pair on HF; a collaborator's unit, 16 Dec 2026, and the corrected teardown; the owner, 21 Dec 2026: no more PA photos). No photo gates anything past 27 W: the drain feed (row 51) is a meter reading and the NTC's place (row 52) comes from the heat run (§3 B).
7. The heat run (the owner at the radio; Sonnet runner): §3 B. Needs 2, and 3 for the keyed voltage.
8. `pa-derate` (Opus xhigh to design, Opus high to build, about 45): the per-band cap from 4-5, a temperature derating curve and a duty budget from 7, a check that watts follow drive; host tests; every bound in the model table. Needs 4, 5, 7, and row 52 for the curve's margin.
- VHF/UHF: the same procedure with the 6 W limit, after `vu-trace` (job G) and tx-plan row 21.

## Notes
- Brief against the files: the brief's CW figures (4-22 W) are not in `power-run-16dec.md` at the base; the merge of `origin/master` brought them. `CLAUDE.md` calls `uhsdr/` gitignored; `docs/working.md` and the tree have it in this repository since issue #2.
- Docs made out of date: tx-plan's "SWR trip: built, not seen tripping" (seen on 60 m, 16 Dec); `tx-protect.md`'s "OFF (1) or 2-10" (the lowest is 2, `tp.h:25`).

Next: none for this job. The coordinator merges; jobs 1-2 first.
