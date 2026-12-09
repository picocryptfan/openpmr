# tx-vu: our rules decide TX above 32 MHz

Fork `tx-vu` e15ba728, main `tx-vu` 6daf8d5d (code). 9 Dec 2026. Checks at the end.

1. **The rule.** `radio_management.c:1101-1123`: on `PMR171_BOARD`, `ValidateFrequencyForTX` asks only `Pmr171TxPolicy_FreqOk` (`pmr171_txpolicy_glue.c`, = `Pmr171TxPolicy_Check` OK: the TX range, `txp_hw_bound`, the board by model id and variant A, the calibration, TX lock, region). `mchf_pa`'s 1.8-32 MHz is asked only on other boards. `txp_hw_bound` is one const table, not yet keyed by model (as before; the board check is).
2. **Oscillator.** No refusal: on the PMR-171 the Si5351 isn't the LO and `Si5351a_PrepareNextFrequency` returns `OSC_OK` at every frequency (`osc_si5351a.c:392-396`), as the dummy does (`osc_interface.c:36-39`). Left as is, with a comment.
3. **Other gates above 32 MHz** (key path `radio_management.c:1390-1470`):
   - txswitch: `PMR171_VU_CONFIRM` 0 and `PMR171_DAC_VU` 0 (`txswitch.c:26-36`): every VHF/UHF key-up refused. Was the generic 45; now its own reason 57 "TX off: V/UHF drive not known" (`txsw_vu_unknown` `txswitch.c:113`, check `radio_management.c:1429`). Ours, left closed.
   - txcarrier: FM from 17 MHz goes BK4819 direct; `pa36_fm_hi`, `bw43_fm_hi` are -1 (`pmr171_txcarrier_glue.c:49-50`), tone table not decoded: refused. Now its own reason 58 "TX off: FM >17 MHz not known" (`txc_fm_hi_unknown` `txcarrier.c:56`, check `radio_management.c:1438`). Ours, left closed.
   - exp 2 branch: model 6 known up to 174 MHz (`txswitch.c:133-141`). TX paths: PB1 to 74 MHz, PA9 118-225 and 300-520 (`txswitch.c:66-71`).
   - Watt limit: HF/VU split at the board's `vu_from_hz` (`pmr171_txprotect_glue.c:88`, `txprotect.c:102,137`), defaults 21 W HF, 6 W VU (`txprotect.h:37-38`); unchanged.
   - SWR trip and meters: `coupling_calc[ts.coupling_band]` (`pmr171_meters_glue.c:69`), the band from UHSDR's table (`radio_management.c:1755-1766`: 6 m below 60 MHz, then 2 m, 70 cm). Whether those factors were measured on this radio: not checked here. A finding for review, not changed.
4. **This radio (PMR-171, A 2), Filters and Wide open alike** (all inside the bound and Canada's plan; the runtime protections assumed passing as on the 9 Dec 7.240 MHz key-ups):

   | Freq, mode | Result |
   |---|---|
   | 50.2, 52.525 FM | refused, 58 FM >17 MHz not known |
   | 146.52, 147.42, 446.0, 445.95 FM | refused, 57 V/UHF drive not known |
   | 144.2 USB | refused, 57 |
   | 50.125 USB | passes the policy, IF, IQ (A 2 model 6 plain) and exp 2; keys only if the unit's store holds 6 m's TX level and power factor (`txsw_cal_refused`, `Pmr171EepromCal_HfFactor`), else 45 TX values not known. Which: not known without the unit's store |
5. **CAT mode.** `RadioManagement_IsApplicableDemodMode` (`radio_management.c:~2125`) with UHSDR's default `AUTO_LSB_USB_60M` (`ui_configuration.h:115`) allows only LSB below 10 MHz, so `glue_set_mode` dropped USB silently. The 12:12 dial frequency isn't in `tx-selftest-9dec.md`; that session was on 40 m, where this holds. Fix: `cat_mode_applies` (`cat_dispatch.c:91`): a CAT LSB/USB always applies; others keep the enable (`pmr171_cat_glue.c:232`).
6. **Tests** (host): `test_txp_glue` 8 table rows x 3 ranges, past the bound (32.5, 500, 530 MHz), TX lock; `test_txswitch`, `test_txcarrier`, `test_txrefuse` (57, 58), `test_cat` (`t_cat_mode`). Failing with the edit out: `txsw_vu_unknown` returning 0 (test_txswitch.c:24,34), `txc_fm_hi_unknown` returning 0 (test_txcarrier.c:141,143 and 2 more), `cat_mode_applies` returning the enable (test_cat.c:731). The validate test checks the glue; `radio_management.c` itself has no host test.

Docs: `docs/protocol.md` PTT_STATE codes 56-58 added.

Checks (fork e15ba728; main 6daf8d5d code, 78b17547 with the panelsim stubs): `firmware-pmr171` rc 0, 36 warnings, layout, pins (57), legacy ok, bank 1 free 83,696 B (floor 65,536); `firmware-pmr171-rx` rc 0, 36 warnings, layout, pins (53), legacy ok, 155,052 B free. ELF `build/flash/tx-vu-e15ba728.elf` exists. panelsim 126/126 scenes (78b17547). `node --test web/test/` 269/269 (5a2ff89e). The five touched host suites pass. `make check test`: NOT run to the end; stopped at test_hopsync for the call budget (no failure seen before it).

Next: `make -s -C firmware check test FLASH_SRC=/nonexistent` on 78b17547 (or the merge); then the coordinator's 50.125 MHz USB key-up, the only table row not refused by our code.

## tx-vu-2 (9 Dec 2026)

1. **CAT mode in TX** (fork 015ef962, main 8b7bfeb7): `cat_dispatch.c` 0x0A ignored while keyed (echo kept); `glue_set_mode` returns in TX (`pmr171_cat_glue.c:226`). `t_cat_mode_keyed` (`test_cat.c`): the review's three inputs, each failing with the fix out (6 checks).
3. **CAT FM**: (5, 5) is WFM, which has no UHSDR mode (`mode_from_cat` false, by design). (6, 6) NFM: `IsApplicableDemodMode(DEMOD_FM)` (`radio_management.c:2156`) needs "FM on Mode" (`FLAGS2_FM_MODE_ENABLE`, off by default, a Mode-key setting per its own help text) or 10 m; at 7.165 MHz it's false unless that setting was on (the unit's setting then: not known). Bug: fixed in `cat_mode_applies` (NFM applies when UHSDR's I/Q shift is on). `t_cat_mode` NFM rows fail with the fix out (2 checks). Same drop on the link's SET (`pmr171_oproto_glue.c:391`) and for AM (off by default): not changed, for review.
2. **Coupling factor** (fork f25654b0, main 96edfa3a): the store holds UHSDR's coupling ids (91-96, 311, 312; `eepromcal.c:25`), 6 m's (312) too, so the review's "6 m is UHSDR's default" holds only when 312 isn't in the store. Key-up refused, 59 "TX off: meter cal not known" (`txrefuse.c`; `radio_management.c` after 58), unless the start-up read gave the frequency's coupling band's factor in range (`eepromcal_cpl_band`, `eepromcal_cpl_held`, `eepromcal.c`; `Pmr171EepromCal_CouplingHeld`); none from 60 MHz, so 60 MHz up is refused. A held factor is copied into `swrm.coupling_calc` at every start-up (`Pmr171EepromCal_LoadTx`): it replaces a factor changed in UHSDR's menu. Above 60 MHz the meter uses x1, not the last band's (`pmr171_meters_glue.c:68-72`). `test_cpl_held` (11 checks fail with the range check out), `test_txrefuse` 59. A first version keyed on the forward/SWR trims (2e0d2958, b7bbbb79) is replaced.
   **This radio** (both SWD reads of the stock's store, 30 Nov 2026, presence only): ids 91, 92, 311, 93-96 and 312 all held in range, so 160 m to 10 m and 6 m below 60 MHz pass this rule; 60 MHz and up are refused (59). Whether the store changed since: not known; the start-up read decides.
Checks (fork f25654b0, main 96edfa3a code): `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok (57), legacy ok, bank 1 free 83,184 B (floor 65,536); `firmware-pmr171-rx` rc 0, 36 warnings, layout, pins (53), legacy ok, 154,740 B free. ELF `build/flash/tx-vu-2-f25654b0.elf` exists. Host suites touched: test_cat, test_eepromcal, test_txrefuse pass. `make -s -C firmware check test FLASH_SRC=/nonexistent` on main 89f3ee59 (code 96edfa3a): rc 0, run to the end, 125 pass lines, no FAIL or make error line (a first run, rc not captured, ended with none too). panelsim: NOT run (stubs.c and radio_management.c changed). `node --test web/test/`: not rerun (no web file changed).
Next: run panelsim on 96edfa3a; review the start-up copy of the store's coupling factors over UHSDR's menu value, and the link's SET and AM drop (item 3).
