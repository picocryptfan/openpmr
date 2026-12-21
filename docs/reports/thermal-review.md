# thermal-review: the temperature limits of the PA and the TX path (16 Dec 2026)
Brief `docs/briefs/thermal-review.md`. Static only: reports, docs and code read at `cc52b155`; no radio, no build, no code change. Paths: `tp.c`/`tp.h` = `firmware/txprotect/txprotect.[ch]`, `tpg.c` = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txprotect_glue.c`, `lg.c` = the same folder's `pmr171_lights_glue.c`, `lights.*` = `firmware/lights/`, `meters.*` = `firmware/meters/`, `uc.c` = `uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c`, UR n = `docs/hardware-unknowns.md` row n, SF = `docs/stock-firmware.md`, HWR = `docs/hardware-reference.md`. Every figure marked "arithmetic" is worked from the cited figures, not measured.
- Brief against the files: `pa-safety.md` is not merged; read from its worktree (draft PR #28). UR 77-82 are not on `master`: they are on the unmerged `tuner-plan` branch, read there at `9df07d47`. The brief's "the stock's 70 C cut-back": SF § 3 TX protection row says the stock refuses the next key-up only, never cuts or steps a transmission (medium); the step to 1 is ours.

## 1. Parts in the TX path that heat can harm
| Part | What is known | Thermal limit, source | Seen by the NTC? |
|---|---|---|---|
| HF final(s) | an RD06HHF1 driving a push-pull RD15HVF1 pair, known from the photos we have: the teardown page as corrected 15 Dec 2026, and a collaborator's unit (their microscope photos, 16 Dec 2026; UR 49, `pa-study.md` §3) | RD06HHF1: channel 150 °C, 4.5 °C/W junction to case, 27.8 W at a 25 °C case, drain 3 A. RD15HVF1: 150 °C, 2.6 °C/W, 48 W, 4 A. Datasheets p.1-2 (fetched by the coordinator, not kept: `pa-study.md` §2, §5) | not known: the NTC's place against the finals (UR 52) |
| HF driver | the RD06HHF1 drives the RD15HVF1 pair (a collaborator's unit, 16 Dec 2026; the photos we have). The teardown names an HMC482ST89 ahead of each chain; "H482" read at HF_IN on another unit (UR 49) | HMC482ST89: no figure in our docs, not known. RD06HHF1: as above | not known |
| Bias | DAC1 PA4/PA5 set gate voltages by a path not traced (UR 50). The stock's DAC rule has no temperature input (`pa-study.md` §1); ours copies it | how the standing current moves with heat is in the datasheet curves, not read (`pa-study.md` §4): not known | no: nothing feeds the temperature to the bias |
| Output transformer | the HF finals sit under it on a photo whose unit is not known (UR 49) | core and wire not known: not known | not known |
| Low-pass filters and relays | the 13-filter TX_FILTER bank (owner's photos; the teardown puts it before the PA, `pa-study.md` §3) and the expander 3 low-pass, latching relays, eight settings (HWR "Low-pass filters") | relay part, contact rating, toroid cores: not known (`pa-study.md` §3, §5) | no other sensor: the stock reads six ADC inputs, one a temperature (`adc-meters.md`, high) |
| Tuner relays and coils | 20 latching relays, two coils each (HWR "Tuner relays"); part not known (UR 78) | not known | no |
| SWR coupler | forward PC3_C, reflected PF9; its place against the tuner not known (UR 77) | not known | no |
| Supply input and fuse | the manual: 9-18 V in, 6 A at 13.8-15 V for full power (`pa-study.md` §3). No doc names a fuse; no shunt found at another unit's DC input (UR 53, not proof) | not known (the 6 A is the manual's supply need, not a part rating) | no |

- The sensor: a 10 kohm NTC, B 3435, 2 kohm up to 2.5 V, from the stock's formula (`adc-meters.md`, high for the arithmetic); its part and tolerance not known. Near 70 °C a degree is about 30 counts (arithmetic: 2149 at 70, 2119 at 71), so the ADC is not the limit. One read per 80 ms (`meters.h:19`), averaged over 32 (`meters.h:17`, `meters.c:163-167`): a new whole-degree value every 2.56 s, the mean of the last 2.56 s (arithmetic).

## 2. Our limits today and the stock's
| Limit | Ours | Stock |
|---|---|---|
| Hot: key-up refused | from 71 °C (above 70 in whole degrees), clear at or below 64 (`tp.c:19`, `:94-99`, `:173`) | over 70 until 64; the next key-up only (SF § 3 TX protection row, medium) |
| Reading unknown or outside -40 to 125 °C | key-up refused (`tp.c:89-90`, `:172`) | not known |
| Hot while keyed | step 1 until unkey, never unkeys (`tp.c:158-159`, `:164`, `:217-232`; `tpg.c:172`) | not cut, not stepped (SF, same row) |
| Reading goes unknown while keyed | nothing until unkey: "an unknown reading leaves the state" (`tp.c:94`), and only a latch unkeys (`tp.c:162-164`) | not known |
| Fan | on at FAN-EN-TEMP 30-70, default 45, off 1 below (`lights.h:19-21`, `uc.c:423`); FAN-AUTO on: on-time 25 % at 30-39 °C, 50 % at 40-49, 75 % at 50-59, full from 60 (`lights.h:44-48`, `lights.c:8`); full in TX with no reading (`lights.c:66-73`); updated once a second (`lg.c:104`) | 30-70, default 45, off 1 below, four levels (SF § 3 FAN rows) |
| TX timer | 40-60 s or OFF, default 60, every power level, unkeys (`tp.h:27-29`, `tp.c:150-154`, `uc.c:621`) | the same range and default; HF only at full power (SF § 3 TOT-TIMER, medium) |
| A second copy of 70/64 | `meters.c:12` (`meters_temp_high`, `meters.c:127`; `test_meters.c:305-307`) | none |

## 3. Each limit: safe, too tight, or not known
- 71 °C refuse, 64 clear: not known. It hangs on the NTC-to-case gap (UR 52); the finals are the RD15HVF1 pair (UR 49, from the photos we have). Arithmetic from the datasheets, 13.8 V, 55 % (the RD06HHF1's minimum at its rated point, not at these watts; the RD15HVF1 gives none at HF), the NTC read as the case:
  - one RD06HHF1 at 21 W (40 m): 17.2 W lost, case under 72.7 °C: 2 °C over our limit, no margin to count on.
  - one RD06HHF1 at 27 W (80 m FM, `power-run-16dec.md`): 22.1 W lost, case under 50.6 °C, and 3.6 A against its 3 A (as `pa-safety.md` §2). Our limit would then be unsafe, and no temperature limit makes 27 W safe.
  - two RD15HVF1 sharing 27 W: 11.0 W each, case under 121 °C: wide headroom (push-pull pair, from the photos we have: a collaborator's unit, 16 Dec 2026).
- Too tight: nothing shown. No confirmed figure for this unit's parts, efficiency or NTC place, so no headroom can be counted. The stock's 70 °C has no stated basis, and the stock may itself be broken.
- Step to 1 while keyed: not known. Safer than the stock, which runs on, but it never stops TX, and how much step 1 cools the PA is not measured. With the timer OFF nothing else ends the key-down.
- Unknown reading while keyed: not safe (a gap, from the code). A sensor that opens or shorts mid-transmission reads outside -40 to 125 and is ignored until unkey: up to 60 s, or with no end with the timer OFF. The SWR trip counts NaN as over (`tx-protect.md` § Limits as built); the temperature does not.
- Reading lag: not known. 2.56 s for each value is ours (above); the lag from die to NTC is not known (UR 52).
- Fan at 45 °C: not known. The fan's airflow and the NTC's place are not measured; 45 is the stock's default.
- TX timer 60 s: safe as a bound on one stuck key-up; nothing bounds key-ups back to back (`pa-safety.md` §2).
- Filters, relays, tuner, coupler, supply and fuse: not known, and no sensor sees them; only the watt limit and the timer bound their heat.

## 4. Recommended limits and defaults for the new temperature setting
| Item | Recommendation | Backed by |
|---|---|---|
| Setting | PA TEMP LIMIT in °C, 40-70, default 70 (trips from 71 in whole degrees, as today); its ceiling in the table keyed by model id and variant | cautious choice: the stock's figure, not confirmed for this unit. No value above 70 until UR 52 and `pa-safety.md` § 3 B |
| At the limit, keyed | trip like the SWR one: the one stop (`tpg.c:97-106`), unkey, held until PTT is released, HIGH_TEMP shown | the owner's ask; choice |
| Clear | key-up refused until at or below the limit less 6 (64 at 70) | the stock's hysteresis (SF, medium); choice |
| Before the trip | keep the step to 1 at the limit less 5 (65 at 70) | choice; whether step 1 cools is not measured |
| Unknown or out-of-range reading, keyed | trip, as an SWR NaN does | the gap in §3; choice |
| One source for the bound | `meters.c:12` and `tp.c:19` both carry 70/64: one value from the setting, or the setting drives both | code |
| TX timer | keep default 60; the menu text says that with OFF the temperature trip is the only end to a key-down | choice |
| Fan | keep FAN-EN-TEMP 45 (the stock's); 30 for the heat run, as `pa-safety.md` § 3 | not backed: airflow not measured |
| Derating curve, duty budget | none until the heat run (`pa-safety.md` job 8) | not known |

## 5. Measurements and photos that would let the limits move, best first
1. Done: the HF finals are known from the photos we have, the RD15HVF1 pair (UR 49; the owner, 21 Dec 2026: no more PA photos), so the case limit at 27 W is the pair's figure in §3.
2. Dropped (the owner, 21 Dec 2026: no more PA photos); the NTC-to-case gap comes from item 4's thermocouple (UR 52).
3. Keyed supply current at step 25 on 80 m and 40 m from the owner's supply meter, if it shows current, with the keyed voltage (`pa-safety.md` job 3): real loss = V x I less P out, in place of the 55 % figure.
4. A thermocouple on the final's tab beside the NTC through the heat run (`pa-safety.md` § 3 B): the NTC-to-case gap and lag, the figure a higher limit needs.
5. The heat run's rise and fall rates, and one key-down at step 1 when hot: does step 1 cool the PA.
6. Photos and markings of the low-pass relays and toroids, the tuner relay (UR 78), the coupler and the supply input (any fuse): their datasheets.
7. The same heat run with the fan forced full against FAN-AUTO: the fan's worth.

## Our docs against each other
- `pa-study.md` §3: case "under about 74 °C" at 21 W; its own figures give 72.7 °C (17.2 W x 4.5 °C/W from 150).
- `adc-meters.md:43` "what bit 2 stops is not traced" against SF § 3 TX protection row: the next key-up is refused (medium).
- HWR "Third-party teardown" table, RD15HVF1 "VHF/UHF finals" against `pa-study.md` §3's collaborator reading (both say so already).

Defaults chosen here: every row marked "choice" in §4. Tests: none (docs only). Docs made out of date: none.

Next: none for this job. The coordinator merges; `power-watts` takes §4.
