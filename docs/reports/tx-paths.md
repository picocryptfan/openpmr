# tx-paths: every path that can key TX, against the gate and CODEOWNERS (static, 15 Dec 2026)

Brief `docs/briefs/tx-paths.md` (issue #3). Read only: the fork at `eaf48bce4` (`uhsdr/mchf-eclipse/`, short `D/` = `drivers/`), `firmware/` from this worktree at `788292e9` (whether test.11 built from this same `firmware/` tree is not known). CODEOWNERS as `origin/docs-contributing` has it. No build, no device.

## Result
21 key-up entries found; every one reaches RF only through `RadioManagement_SwitchTxRx` (`D/ui/radio_management.c:1365`). **No path found that keys TX without the gate.** The gaps are in CODEOWNERS: the hardware guards below the gate, the protection tick's call site, and every requester.

The funnel: each requester sets `ts.ptt_req` (`radio_management.c:2172`, refused while broadcast FM is open, :2167) or calls `RadioManagement_Tune` (:790). The only TX calls of `SwitchTxRx` are :2213 (`HandlePttOnOff`) and :790 (TUNE); :803, :990, :1331, :2254, :2276 are RX. In `SwitchTxRx`: refused from an interrupt :1367-1374 and with FM open :1378; `ValidateFrequencyForTX` :1457; `Pmr171TxPolicy_KeyUp` :1490 (TX lock, TX range, filter and PA bound, `D/pmr171/pmr171_txpolicy_glue.c:61-92`, range at `firmware/txpolicy/txpolicy.c:89`; the lock test's own line not pinned); `Pmr171TxProtect_KeyUp` :1495 (SWR, PA temperature, battery, TX timer); CW practice, carrier fault, TX IF, VHF/UHF, FM-high, coupling, TX path, hop, crypt :1501-1571; only then the switch steps :1632-1636. Each move while keyed is checked again (:965-969). While keyed, `Pmr171TxProtect_Tick` (`D/ui/ui_driver.c:8266`; `pmr171_txprotect_glue.c:127-160`, watt limit fed in :152-153) unkeys whatever keyed, tune included (:113-125). So SWR trip, watt limit, TX lock and TX range hold on every row; UHSDR's TX-disabled CW key-up (:1466-1470) still meets the policy at :1490.

RF-out writes: PB1/PA9 high only in `Pmr171TxSwitch_Run` (`pmr171_txswitch_glue.h:49-85`), called only at `radio_management.c:1634, 1636, 1720, 1738`, and checked statically (`pmr171_full_pins.h:4-12`, `tools/check-pmr171-pins.py --full`). Expander TX bits: `expander_key_set` only from `pmr171_txswitch_glue.c:202`; every other expander writer (tuner, rfpath, bt, lights, expander glue, txprotect's PA off) uses `expander_set`, which refuses TX-side bits (`firmware/expander/expander.h:10-13, 60`). DAC drive: only `pmr171_txswitch_glue.c:210` (`codec.c:131` is under `#ifndef PMR171_BOARD`, :122). BK4819 TX bits: `bk4819_write_keyed` only from `pmr171_txcarrier_glue.c:151` (key, unkey, move steps) and :252 (FM PA level, only while keyed, :240); the library refuses unkeyed TX writes (`firmware/bk4819/bk4819.c:65-79`). `Pmr171TxCarrier_Key` only at `radio_management.c:1678`.

## Paths (gate: R = request, then `HandlePttOnOff` :2213; T = `RadioManagement_Tune` :790; both end in `SwitchTxRx` :1490/:1495)
| # | Path | Entry (file:line) | Gate | CODEOWNERS |
|---|---|---|---|---|
| 1 | Mic PTT line (EXTI) | `D/pmr171/pmr171_pttpin_glue.c:90`, from `stm32h7xx_it.c:244-246` | R | yes |
| 2 | Dit/dah paddles | `pmr171_pttpin_glue.c:91`; also `src/uhsdr_main.c:107,119,134,152` (reached on this board: not known) | R | glue yes, main no |
| 3 | TUNE key, plain carrier | `D/pmr171/pmr171_uikeys_glue.c:827` (pre-check :815) | T | no |
| 4 | TUNE / long TUNE, ATU tune | `pmr171_uikeys_glue.c:945-946` to `pmr171_tuner_glue.c:323` (check :170) | T | uikeys no, tuner yes |
| 5 | CAT FT-817 PTT ON | `D/cat/cat_driver.c:1190` to :50 (built via `pmr171_ft817.c:28`) | R | no |
| 6 | CAT virtual RTS PTT (off by default, :81) | `cat_driver.c:1369-1375`; RTS rule `pmr171_oproto_glue.c:178-183`, `firmware/rtsrule/rtsrule.h:2-11` | R | no |
| 7 | CAT PTT, our glue | `D/pmr171/pmr171_cat_glue.c:284` | R | no |
| 8 | CAT TUNE control | `pmr171_cat_glue.c:515` to row 4 | T | no |
| 9 | Operator protocol PTT (USB) | `D/pmr171/pmr171_oproto_glue.c:370`; its text sends :1274 to row 13 | R | no |
| 10 | Bluetooth PTT | `D/pmr171/pmr171_bt_glue.c:174` | R | no |
| 11 | VOX | `D/pmr171/pmr171_vox_glue.c:52`; holds TX `radio_management.c:2229-2230` | R | no |
| 12 | CW keyer / digi char buffer (CW, RTTY, PSK) | `D/audio/cw/cw_gen.c:625` (may run in the I2S callback: taken on the main loop) | R | no |
| 13 | Text send CW/RTTY/PSK, CW beacon | `D/pmr171/pmr171_cwtext_glue.c:256, 503` (pre-checks :152, :283-288, :413, :490) | R | no |
| 14 | Auto-call | `D/pmr171/pmr171_acall_glue.c:140, 164` to row 13 (pre-check :157) | R | no |
| 15 | FT8, FT4 | `D/pmr171/pmr171_ft8_glue.c:338`; hold as row 11 | R | no |
| 16 | JS8 | `D/pmr171/pmr171_js8_glue.c:409` | R | no |
| 17 | Olivia | `D/pmr171/pmr171_olivia_glue.c:271` (pre-check :291) | R | no |
| 18 | APRS | `D/pmr171/pmr171_aprs_glue.c:235`; hold as row 11 | R | no |
| 19 | SWR sweep (test tool) | `D/pmr171/pmr171_uiapps_glue.c:2669` to `pmr171_swrsweep_glue.c:95` (check :27) | T | uiapps no, sweep yes |
| 20 | UHSDR keyer buttons | `D/ui/ui_driver.c:7391` (outside the `!PMR171_BOARD` block :7356-7363; reachable: not traced) | R | no |
| 21 | USB keyboard F1 | `ui_driver.c:8123` under `USE_USBKEYBOARD` (`hardware/uhsdr_board_config.h:159-163`; USB host live on this board: not known) | R | no |

No key-up found for: DMR (`Pmr171TxPolicy_DmrPtt`, `pmr171_txpolicy_glue.c:111`, has no caller), Koch and WSPR (none in their glue), FT2 and Hell (no glue key-up found; whether they send is not known: settle with `grep -rni 'ft2\|hell' D/pmr171`). `ui_driver.c:7359, 7491` are inside `!PMR171_BOARD`. DTR keys nothing (`cw_gen.c:773` only ends a send). CAT latch: `cat_ptt_active` is set when asked (`cat_driver.c:51`), not when keyed; a refused CAT key-up leaves it set until PTT OFF, which holds off the auto return (:2229) but can't re-key (`ptt_req` cleared :2226). Aram's note on latching: not found by a search of issue #3's comments for "latch" (whether `gh` returned the comments is not confirmed).

## CODEOWNERS lines to add
Tier 1, guards below the gate (a change here could move a TX bit without it):
`/firmware/bk4819/` `/firmware/expander/` `/firmware/rtsrule/` `/tools/check-pmr171-pins.py` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_bk4819_glue.*` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_full_pins.h`
Tier 1, the running protection's call site: `/uhsdr/mchf-eclipse/drivers/ui/ui_driver.c` (:8245, :8247, :8266 drive the sweep, tuner and protection ticks; the whole file is busy, so moving the ticks into a covered file is the other choice: the coordinator's call).
Tier 2, requesters and holds (gated, but they own pre-checks, holds and the CAT/RTS rules): `/uhsdr/mchf-eclipse/drivers/cat/cat_driver.c` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_ft817.c` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.*` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.*` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_bt_glue.*` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_vox_glue.*` `/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.*` `/uhsdr/mchf-eclipse/drivers/audio/cw/cw_gen.c` `/uhsdr/mchf-eclipse/src/uhsdr_main.c`
Every `/uhsdr/` line matches nothing until the fork is folded in (CODEOWNERS lines 3-4); whether the fork repository has a CODEOWNERS of its own was not checked (`git -C uhsdr ls-files .github`).
