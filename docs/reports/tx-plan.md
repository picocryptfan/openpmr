# tx-plan: open TX power, meter and protection items, and the jobs to run now (16 Dec 2026)

Brief `docs/briefs/tx-plan.md`. Branch `tx-plan` from master 0cf143e1. Read only: STATUS, work-plan § Phase 3, findings, the newest report of each TX series, issue #15, and code to settle claims. No code change, build, radio or SWD.
Brief against the repository: the "-3" series are sections of `power-steps.md`, `txc-fm-digi.md` and `tx-carrier.md`; the glue is in `uhsdr/mchf-eclipse/drivers/pmr171/` (`g/` below), not `drivers/ui/pmr171/`; 59 report files match the brief's name patterns, not about 90. `fw/` is `firmware/`, `rm.c` is `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`, `uc.c` is `.../drivers/ui/ui_configuration.c`.

## 1. Open items
| Item | State | Evidence | What settles it |
|---|---|---|---|
| TX on the bands the filters allow | seen on the radio | the owner's radio transmitted on every band the filters allow (the owner, relayed by the coordinator about 03:25 UTC 16 Dec; mode and step not recorded here) | done |
| Power per step, FM, 40 m | step 25 seen: 23-25 W on the owner's meter (STATUS, 15 Dec); steps 1-24 not measured | the step scales the I/Q factor (S/25, capped 0.55); DAC1 comes from the band's calibration, not the step (drive-gate.md §1, cw-drive.md) | rows 5-8 |
| Power per step, SSB, AM, DIGI, other bands | open, not measured | the last readings are 9 Dec's, on our own meter (tx-selftest-9dec.md items 8-9) | row 17, then a later sitting |
| Meter forward scale | built, not run | setting 876, default 100 = x1 (`uc.c:625`; `fw/meters/meters.c:79`, `:204`); tx-meter fdeef8d2, fork b038951c4. At x1 the curve tops out near 11.9 W, so 23-25 W read about 1 W | rows 5-9 |
| Meter reflected and SWR shown | open | about 1.0 shown where 1.9 was real (tx-meter.md § Cause): the stock's `rev - 0.1 x fwd` rule (`meters.c` `meters_power`); 6 m coupling is UHSDR's default 100, not measured (tx-review-6.md #4) | job B; a known mismatch, the owner's call (row 19) |
| Forward trims imported | not known | tx-meter.md § Cause (ids 440-455, `pmr171_eepromcal_result`) | row 1, receive only |
| FM power loop, 10 m from 28 MHz | built; issue #15 unconfirmed (the owner, 16 Dec: 95 % sure the tester was not on FM); job `fm-10m` has it | the loop takes the scaled forward watts (`g/pmr171_meters_glue.c:109`) times 16 x 30 / 34 = 14.1 (`fw/txcarrier/txcarrier.c:34-37`) | `fm-10m`; job A |
| Watt limit | built, not run | a trip after 25 results over, not a hold; on by default, HF 21 W, VHF/UHF 6 W (`uc.c:622-624`, `fw/txprotect/txprotect.h:37-38`); acts on the low reading until the scale is set; 6 m counts as HF (`txprotect.c:20`, VHF/UHF from 100 MHz) | row 10, after row 9 |
| CW drive | open | 10 W against FM's 23-25 W at step 25 (STATUS, 15 Dec); same factor and DAC1 as FM (cw-drive.md); leads: exp 0 bit 3 in CW (Aram's reading), the HF strobe held low through CW (`fw/txswitch/txswitch.c:206-209`), the zero-IF tone, CW's sideband | job C, rows 11-16 |
| SWR trip | built, not seen tripping | VSWR-THRESHOLD default 3, lowest 2 (`uc.c:379`); 25 results in a row; every trip drops PA9 and PB1 (power-limit.md item 1) | row 19 |
| PA temperature trip | built, not seen | refuses from 71 °C, clears at 64, an unknown reading refuses (`txprotect.c:19`, `:90`, `:96`, `:98`); the keyed peak is in `pmr171_txlast` (tx-meter bb21f7d4) | job F; each row's `diag` |
| Supply trip | built, not seen | low at 5.50 V, high 18.01 V HF, 17.51 V VHF/UHF (tx-protect.md § Limits) | job F |
| TX timer | built, not seen | default 60 s, range 40-61 (`g/pmr171_txprotect_glue.h:21`, `uc.c:621`); a held PTT doesn't key again (protect-trace-4) | row 18 |
| VHF/UHF drive | refused by design | `PMR171_VU_CONFIRM 0` (`fw/txswitch/txswitch.c:36`); no power from the V/UHF port keying HF or VHF (the owner, 10 Dec) | job G, then row 21, then a job sets the confirm |
| Dots after a key-up | built, not run | the unkey sets exp 2 bits 3-4 again (`txswitch.c:518` `txsw_unkey_rx`; de71bd1d, fork a75263357) | row 5 |
| Keyed expander differences | open | ours keeps exp 0 bit 3 (speaker amp) set and holds exp 5 bit 14 low keyed (`fw/expander/expander.c:53`); exp 1 bit 8 and exp 4 bit 3 differ too (tx-current.md addendum); no effect at 0.06 W, at full not known | rows 5-8 (expander reads in `diag`) |
| No link pushes while keyed | open | no TX_STATE or STATE came during the 15 Dec key-ups, cause not known (tx-meter.md § Cause) | job E; row 2 |
| Stock's power and CW | open | stock CW never measured; on Aram's stock the RAM forward and SWR stayed 0.01 and 1.0 keyed (STATUS, 15 Dec) | rows 20-21 |
| Channel power | open | a channel holds UHSDR's five slots (steps 1, 2, 6, 25), not any step (power-steps.md § Next) | job I |
| HF band index at 14.2 MHz, 3 against 5 | open, low | tx-cal-3.md | row 20 |
| More power, safely | open | pa-study.md §5 | the heat run (pa-safety §3 B); no PA photos needed (the owner, 21 Dec 2026) |

## 2. The owner's testing list
Each row is one key-up or one reading, with the owner there and told first. 40 m, 7.165 MHz FM, 3 s, into the antenna through the ATU unless the row says otherwise; `run.py diag` after each key-up, its output saved per row. "WoM" marks a row already in STATUS Waiting on me (15 Dec 06:45 UTC unless dated), so it isn't asked twice.
1. Receive, no key-up: SWD read of `pmr171_eepromcal_result` and ids 440-455 (trims imported or x1). New.
2. Step 1, a keyed SWD read at 1000 kHz (`run.py --swd-khz 1000`), with the link's `sub[]` and the CDC send state. WoM item 5; the link reads are new.
3. Step 1, USB by CAT: one keyed read (tuner latch timing, PTT source bits). WoM item 6, from 10 Dec.
4. Step 1, CW by the mic: one keyed read. WoM item 6, from 10 Dec.
5. Step 5: exp 2 reads 0x1848 after the unkey, then 60 s of waterfall with no dots; the owner's watts and `peak forward` for the scale. WoM items 4 and 1.
6. Step 10: the owner's watts and `peak forward`. WoM item 1.
7. Step 15: the same. WoM item 1.
8. Step 25: the same. Then, no key-up: if the four ratios agree within 10 %, set the Power meter scale to their mean x 100, to the nearest 10 (tx-meter row 2). WoM item 1.
9. Step 25 again: ours within 10 % of the owner's meter. New.
10. Watt limit on, HF 10 W, step 25: it unkeys and `diag` shows the watt limit acted. WoM item 2.
11. CW, 7.030 MHz, straight key-down, step 5, exp 0 bit 3 as the stock leaves it. WoM item 3.
12. CW step 25, the same: watts, and a second receiver notes where the carrier lands (7.030 MHz or two pitches away). WoM items 3 and 6 (`txc-cw-tone.md` row 1).
13. CW step 25, exp 0 bit 3 cleared. WoM item 3.
14. CW step 25, pitch 400 Hz. New (cw-drive row 3).
15. CW step 25, pitch 1500 Hz. New (cw-drive row 3).
16. TUNE at step 25 (CW's generator): watts against row 12. New (cw-drive row 4).
17. USB by the mic at step 25, a whistle, the owner's meter. New (tx-selftest-9dec test (a)).
18. TX timer at 40 s, step 1, PTT held: unkeys at 40 s and doesn't key again. New (tx-protect row 3).
19. SWR trip on a known mismatch: only if the owner allows it, and how to make the mismatch without a dummy load is their call. New (tx-meter row 4).
20. The stock backup flashed (WoM 9 Dec 18:44, the stock sitting): FM and CW at its full power, 3 s each, the owner's meter; one key-up on 20 m with the band index read (tx-cal-3). Our image back after.
21. The stock on 2 m FM, the V/UHF antenna, its settings 1 and 2, DAC1 and the drive values read keyed, a 0.3 W stop (drive-gate.md §4). New.
22. No key-up possible (tx-protect row 1, §3 F, `protect-forced`): flash `firmware-pmr171-protect` (receive only, `PMR171_RX_ONLY`); 40 m, battery 5.52-17.99 V, the PA at least 6 degC under PA TEMP LIMIT (`diag` first). Before the first press and after each, to a file per press: SWD read of `pmr171_protect_forced` (7 bytes: case, seen[5], shown), `pmr171_tx_refusals` and `ts.txrx_mode`. Five presses, each released: the screen shows HIGH_TEMP, HIGH_TEMP, LOW_VOLTAGE, HIGH_VOLTAGE, NO TX: MODEL in turn; seen ends 3 3 4 5 6, case 0, shown 5; `ts.txrx_mode` stays RX and `pmr171_tx_refusals` rises each press. Our image back after. Whether the press needs the owner there is the owner's call. New.
Optional: CAT 0x0C power off (WoM item 6). Not here: 10 m FM at step 1, which is `fm-10m`'s row (issue #15).

## 3. Jobs to run now, without the radio, best first
- A `meter-users` (Opus high, about 35 calls): decide which readers take the scaled watts. The FM loop from 28 MHz must not: it already applies the stock's 14.1, so after row 8 it would settle about 14 times under the step's target (inference from `g/pmr171_meters_glue.c:109` and `txcarrier.c:34-37`, not run). The watt limit must. The tuner's and the sweep's 0.25 W floors (`TUN_MIN_CALC_W`, `SWR_MIN_CALC_POWER`) go with `tuner-plan`. Files `g/pmr171_meters_glue.c:80-110`, `fw/meters/meters.c:196-210`, `g/pmr171_txcarrier_glue.c:236-258`; a host test of the loop at scale 2300 that fails today; `rm.c:1533`'s comment. Give it to `fm-10m` if that job holds the same loop. Needed before row 8 saves a scale.
- B `stock-meter` (Opus high, static, about 40): the stock's shown watts and SWR: where its bar reads, whether it applies 16 x 30 / 34 or another factor, why Aram's RAM values stayed 0.01 and 1.0 keyed, its reflected rule. `tools/stock-ana.sh` on the backup's app, listings outside the repository. Gives rows 5-9 a law to check.
- C `cw-drive-2` (Opus high, static, about 40): the stock's CW path: exp 0 bit 3, the HF strobe and the I/Q level and sideband in CW (cw-drive.md items a-c); a setting or build flag that clears bit 3 for row 13 without SWD writes. Files `fw/txswitch/txswitch.c:200-215`, `tx_processor.c:900-1030`, `cw_gen.c`.
- D `tx-rows` (Opus high, about 40): one runner call per row of §2, with the focus, call and lowest-power guards, `diag` and the expander reads to a file per row; checks `run.py diag` covers every row.
- E `link-keyed` (Opus high, about 30): why no TX_STATE or STATE goes out while keyed (`g/pmr171_oproto_glue.c:1356-1390`, the poll in `g/pmr171_cat_glue.c`); a host test with a full CDC buffer.
- F `protect-forced` (Opus high, about 35): a test-only build that forces PA 71 °C, supply 5.50 V and 18.01 V and an unset model, so each refusal shows on a press that never switches to TX (tx-protect device row 1). The owner says whether that press needs them there.
- G `vu-trace` (Opus high, static, about 35): the V/UHF branch of the stock's `0x08045978` and whether its power setting reaches DAC1 (tx-power-b.md § left, drive-gate.md §2), so row 21 checks a prediction.
- H `tx-docs` (Sonnet, about 15): the doc items in §4.
- I `chan-power` (Opus high, about 45): a channel that holds any step 1-25 (the channel record change, power-steps.md § Next).

## 4. What reports say that the code no longer shows
- tx-review-6.md finding 1, a CAT mode set while keyed never checked: fixed, `g/pmr171_cat_glue.c:264-265` returns in TX (tx-vu-2).
- `rm.c:1533`'s comment and STATUS Waiting on me (15 Dec 18:2x, "FM is refused from 17 MHz up"): the rule starts at 28 MHz (`fw/txcarrier/txcarrier.h:31`, `txcarrier.c:26`) and refuses only when the tone, PA level or BW is not known (`txcarrier.c:142-146`, reason 58 at `rm.c:1540`). No FM refusal at 17 MHz in those; other checks not read.
- work-plan.md Phase 3 item 3 ("1.2-1.3 W against the stock's 21 W"): the owner's meter read 23-25 W at step 25, FM, 40 m (STATUS, 15 Dec). The 1.2-1.3 W was our own forward reading (tx-selftest-9dec.md item 2), which reads about 1 W at 23-25 W (tx-meter.md); the 21 W was the owner's meter. So the gap was most likely the meter, not the output (inference; rows 8-9 settle it).
- power-limit.md item 3 and tx-protect.md ("trims passed as x1"): forward and reflected now take setting 876's scale (`meters.c:79`, `:204`) and the trips take the more cautious neighbour's trim (tx-vu-4.md).
- `docs/stock-firmware.md` doesn't mention setting 876 (0 matches), as tx-meter.md said it should. swr-sweep.md's device row starts with a dummy load; there is none.

Next: the coordinator starts jobs A and B, and reads §2 to the owner.
