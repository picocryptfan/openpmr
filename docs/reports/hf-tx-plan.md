# hf-tx-plan: a TX test plan for every HF band, 160 m to 10 m (20 Dec 2026)
Replaced in part (21 Dec 2026): `docs/reports/hf-survey-plan.md` replaces this plan's order (§3-5) and adds a harmonics map; §0-2 here still hold where it doesn't update them.

Brief `~/.local/state/openpmr/briefs/hf-tx-plan.md` (the owner, 20 Dec: "come up with a safe tx testing plan for the whole HF band"). Branch `hf-tx-plan` from master dfd90147. Docs only: no code, no build, no radio. Ham bands only; the owner's antenna through a tuner, no dummy load. Sources: tx-plan §1-2, tuner-plan §2, stable-plan §2, hf-power, power-steps-16dec (P16), power-run-16dec (R16), hardware-unknowns (HU), pa-temp-limit, pa-safety §1-3, device-runs § TX rows, fm-10m, txlast-raw, and the code at dfd90147.

## 0. What the runners can do today (checked in the code)
- `run.py tx-row` (master): rows 1-21 of tx-plan §2. Our image's rows key only on 40 m (7.165 and 7.030 MHz, `tools/swd/txrows.py:31`, `:69`); the dial guard takes 40 m, 20 m and 2 m (`:34`). The coordinator keys only at step 1, with `--key-by coordinator --owner-ok`. `--owner-watching` and `--swr-skip-owner` are not on master: they are in PR #70 (`txrows-followup`, open).
- `steptable.py` (the 16 Dec step run) is only on branch `link-ptt-log`, PR #94 (open). FM only, every Region 2 ham band, `--owner-watching` required, 5 s key-ups (KEY_S), 35 s rest from the unkey (GAP_S). It stops the run on any trip flag or reason, a PA peak of 60 °C or unknown, peak SWR up 0.3 on the first step, or reflected a ninth of forward (SWR 2) from 0.08 W.
- So every band but 40 m, and every CW or USB ladder off 40 m, needs a runner job first (job H, §5). Tuner memory and auto tune at 2.0 are not in master (no `EEPROM_PMR171_TUNER_MEM`, no auto tune setting), so every step above 1 needs the owner watching. The internal tuner's relays are built off (`PMR171_TUNER_RELAYS`, no build script sets it), so "the tuner" here is the owner's external one, which can't tune below 5 W (R16).
- Each key-up's record (`pmr171_txlast`, TXL3 since #159): peak forward and reflected mW (scaled), peak SWR, step, DAC1 x2, factor, trim and scale, flags and trip reason, PA °C at key-up, peak and unkey, and the raw forward and reflected counts at the peak, unkeyed before, first, steady (last 8) and now. Keyed supply volts are not in it: the owner reads the radio's voltmeter, as on 16 Dec. This radio can't read supply current (HU row 53).

## 1. Step-1 watts per band, and who may key it alone
| Band | Step 1, owner's meter | Source | Coordinator alone at step 1? |
|---|---|---|---|
| 40 m | 0 W FM; 0 W up to step 6 | P16 | yes, by tx-row today |
| 160, 80, 20, 17 m | 0 W FM; 160 and 80 m give watts from step 3, 20 and 17 m from step 9 | P16 | yes once job H lets the runner key there |
| 60, 30, 15 m | not measured (antenna not matched) | P16 | no: not known |
| 12 m | not measured (antenna would not tune) | P16 | no: not known |
| 10 m, FM | 21 W | P16 | no. Cause (fm-10m, merged #36): FM from 28 MHz runs a power loop that reads our meter's 0.01 W floor as under target and climbs to full drive. #36 fixes the climb, but on Aram's radio the first cycle of a step-1 key-up was already over 6.5 W into 50 ohms, before the loop could act (#15): expect watts at step 1 in FM on today's image too. Until #191 (`tune-fm28`, open) merges, a tune, a "." hold or a sweep in FM from 28 MHz keys as plain FM instead of being refused |
| 10 m, CW or USB | not measured; the loop is FM only (`firmware/txcarrier/txcarrier.c:26`) | code | no, until one step-1 key-up with the owner watching shows it low |
P16 ran on the TXL2 image of 16 Dec. Whether today's image gives the same step-1 drive is not known: row B0.3 reads it in receive. Recommendation: the first step-1 key-up on each band with a new image has the owner watching.

## 2. Unknowns and the row that settles each
| # | Unknown | Evidence | Row |
|---|---|---|---|
| U1 | Step-1 watts on 60, 30, 15, 12 m and 10 m CW/USB | §1 | Bn.1 |
| U2 | Watts per step on 60, 30, 15, 12, 10 m; CW, USB, AM and digital on every band | P16 not measured; tx-plan §1 | Bn.4, B9 |
| U3 | Our forward meter against real watts per band: 1/15-1/20, no single scale, a 0.01 W floor below step 9-10 | P16 findings | Bn.4: raw counts and the owner's watts at each step |
| U4 | Reflected and SWR on HF: 1.0-2.6 tuned; 10 m tune read 14.00 with no trip; 12 m tripped at ours 5.30 with the owner's 3. On Aram's radio reflected reads a fixed 22-25 mW whatever the power, at rest and keyed (#15, #150); whether ours has the same offset is not known | P16; #15, #150 | Bn.1: raw reflected at rest against keyed; Bn.2-3: the owner's SWR against raw counts |
| U5 | Supply sag keyed (13.2 V at rest, 12.4-12.7 V after 9 s at step 15), and whether it explains readings that fall during a key-up | P16 | every Bn.4 step: volts before and keyed |
| U6 | 17 m step 21: 33 W falling to 20 W, past the 21 W limit, unseen by our meter | P16 | open until the PA parts are known (U13): steps 21-25 on 17 m are not keyed in this plan; B3.4 is dropped, and B3's ladder (to step 20) has the owner watching each step for a short peak |
| U7 | 17 m step 17: NO_SWR trip after 25 ms; 40 m step 19: a link PTT gave no key-up | P16; causes not known | the runner's record of every step |
| U8 | CW gives 10 W where FM gives 23-25 W (40 m, step 25) | tx-plan §1 | B9, then the CW ladder per band |
| U9 | PA heat: no trip seen; rise per key-up not known; the NTC's place not known (HU 52) | pa-safety §1-2 | PA °C in every row; B10 |
| U10 | SWR trip seen only on 60 m; watt limit, TX timer, supply and PA temperature trips never seen | pa-safety §1 | B0.5, B10, tx-plan rows 10, 18, 19 |
| U11 | HF band index at 14.2 MHz, 3 against 5 | tx-plan §1 | B0.2 on 20 m |
| U12 | Which TX filter each band selects (HU 4, 5) | the stock's table: edges 2.7, 4, 6, 9, 16, 24, 45 MHz | B0.2 |
| U13 | Real watts past 21 W: 80 m gave 27 W, past one RD06HHF1's ratings (arithmetic, pa-safety §2; a collaborator's unit has it as the driver of a push-pull RD15HVF1 pair, 16 Dec 2026); the drain feed (HU 51); the PA parts are known from the photos we have (HU 49) | R16 | not keyed in this plan |

## 3. Order
B0, no RF, the coordinator alone, the radio in receive: 1. `tx-row N ELF --dry-run` once per image (about 100 s, gdb). 2. Per HF band, one `run.py diag` at the band's test frequency: band index, TX filter and low-pass bits (exp 3, exp 7) (U11, U12). 3. `pmr171_txcal_check.hf_pf` and the step-1 factor over SWD (hf-power § Next). 4. tx-plan row 1 (trims imported or x1). 5. Refusals without RF need `protect-forced` (not merged); until then each refusal is seen only keyed.

Then band by band, pa-safety's order: B1 40 m, B2 20 m, B3 17 m, B4 12 m, B5 160 m, B6 80 m, then once the antenna matches B7 15 m, B8 60 and 30 m; B11 10 m last. In each band n:
1. Step 1, 3-5 s, the coordinator alone where §1 allows, else the owner watching. Read the owner's watts, raw forward and reflected counts (reflected unkeyed before against steady, for U4), SWR, PA °C, volts. Over 1 W on the owner's meter (choice): stop the band and report.
2. Tune: the owner's tuner at the lowest step giving it 5 W (P16: 160 m step 8, 80 m 9, 40 m 15, 20 m 14, 17 m 13; the rest not known), a 15 s carrier, the owner watching. On 10 m in CW or USB only, never FM (§1).
3. SWR gate: step 1 and the readable step again (our forward off its floor, P16: 160 m step 5, 80 m 6, 40 m 9, 20 and 17 m 10), 3-5 s each. Go on only with the owner's SWR 2.0 or under on their outside SWR meter. "Reflected under a ninth of forward" is not used until this radio's raw reflected at rest against keyed is known (U4): with an offset like Aram's it needs forward over about 0.22 W to pass on a perfect load, and these steps read 0.05-0.11 W.
4. Ladder: FM carrier (steptable.py) on 160-12 m; CW key-down on every band after job H; on 10 m CW first, and its FM loop only in fm-10m's row 1. Steps 1, 5, 10, 15 while P16 puts the next fifth step under 10 W on the owner's meter, then every step (160, 80 and 17 m from 10, 40 and 20 m from 15); on bands P16 didn't measure, every step once one reads 1 W (choice). No step P16 puts at or over 21 W is keyed: 80 m from 18, 40 and 20 m from 23, 17 m from 21 (P16 is FM on the 16 Dec image; a stop rule acts only after the key-up that breaks it). 5 s each; rest 35 s from the unkey and until the PA is within 2 °C of the band's first reading. Read at each step the owner's watts and SWR, the record, volts before and keyed.

On the air, every band: listen first on a clear frequency, and identify with the owner's call sign; before B3 and B6 (the bands that passed 21 W on 16 Dec), the owner says how their meter shows a short peak (held or averaged).
Stop rules: any one ends the band, and that step is not keyed again. Any trip flag or reason. The owner's meter at 21 W, the HF watt limit's default (`TXPR_WATT_HF_DEFAULT`): ours can't see real watts until the scale is set. A peak past 25 W. PA peak 60 °C or more, unknown, or a rise twice the step before's. SWR up 0.3 on step 1's, or over 2.0 on the owner's meter (the ninth-of-forward rule waits for U4; steptable.py still stops on it, which costs time, not a PA). Keyed volts under 9 V, or 1 V under the band's step-1 keyed volts (choice). Under 7 % more watts on two steps in a row. Any smell, sound or word from the owner.
B9 (40 m): tx-plan rows 11-17 (CW, TUNE, USB). B10 (40 m, after B1): pa-safety §3 B's heat run at the highest step B1 passed, under 21 W.

## 4. Who runs what, and how long
| Block | Who | Length |
|---|---|---|
| B0 | the coordinator alone | about 100 s per image, then one diag per band (not timed) |
| Bn.1 on 40 m; on 160, 80, 20, 17 m after job H | the coordinator alone, the owner told first | one tx-row: up to 120 s waiting, then the hold and 60 s |
| Bn.1 elsewhere, Bn.2-4, B9, B10 | the owner watching | a ladder: 6-10 steps of at least 40 s, 4-7 min a band (all 25 steps: 17 min); link and SWD time per step not timed; the 16 Dec sitting's length not known |
| tx-plan row 19, the SWR trip | the owner, on a mismatch they choose | not known |
| Detector counts into a 50 ohm load; keyed current; the SWR trip on a known load | Aram's bench | since 16 Dec: a 50 W, 50 ohm load on the HF port (SWR 1.02-1.04 from 1.5 to 31.5 MHz) and a regulated 12.0 V supply that logs current, holding 12.0 V up to 2.8 A; the brown-outs were on the earlier 3 A supply, which aramder.md still describes (Aram is updating it). Rows up to about 2.5 W are measured there (forward against a scope, current, raw counts at 80, 40, 20, 15 m): what to expect, not U1-U5 for our radio. Aram's radio is power range 1, so its steps don't compare one for one with P16. Each run needs Aram's OK |

## 5. Jobs this plan needs, and what is not known
- Job H: tx-row keys on every HF ham band with a CW ladder, and #70 and #94 merged, each after a review.
- Not known, and what settles it: step-1 watts on 60, 30, 15, 12 m and 10 m CW (Bn.1); whether 16 Dec's step-1 drive holds on today's image (B0.3, then Bn.1); whether our reflected has a fixed offset like Aram's (Bn.1's raw counts); how the owner's meter shows a short peak (the owner); a sitting's real length (B1's log); keyed current (Aram's bench); heat rise (B10); anything past 21 W waits for HU 49 and 51.

## Questions for the owner (yes is the recommendation; with no answer, the stricter choice holds)
1. The first step-1 key-up on each band with a new image, with you watching? 2. Stop each ladder at 21 W on your meter, not pa-safety's 28 W? 3. Stop at keyed volts 1 V under step 1's?

## Commits
Report: 2432a52d. Fix round 1, Aram's review of 20 Dec (U6 not re-keyed, the ladder, the SWR gate, 10 m FM, Aram's bench): this report's next commit. Not done in it, left to the coordinator: the review's two smaller points (listen first, a clear frequency and identification; the owner's answer on how their meter shows a short peak before B3 and B6). Next: the coordinator reviews; job H's brief, then B0.
