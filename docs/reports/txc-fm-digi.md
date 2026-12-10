# txc-fm-digi: FM from 28 MHz, DIGI and SAM transmit (10 Dec 2026)
Brief `docs/briefs/txc-fm-digi.md`. Static decode of V3.7.2 (SWD backup's app) and V3.7.7 (`FW-NEW.bin`) with `tools/stock-ana.sh`, listings in job scratch only. No device, SWD or key-up. Main `txc-fm-digi` 08c1589e; fork `txc-fm-digi` bd1e19d9.

## Found (address, how, confidence)
1. **0x36 in FM from 28 MHz** (`0x0805f2e8`; V3.7.7 `0x0805f456`, read by hand): 0xFF80 | clamp((L x P / 100) & 0xFF, 0, 7) | 0x38 when model B (`ts+0x5a2`, V3.7.7 `+0x59e`) is 0-3 and the region (`ts+0x5bd`, V3.7.7 `+0x5b9`) is 1-3, else | 0x10. High. On the PMR-171 (model 6) always | 0x10.
   - L = store `+0x2a8 + k`, k from `0x0804591c` (the band index): the serial EEPROM's ids 521-523 (k 0-2) and 532-544 (k 3-15), 0-7 (setup-trace, high). k 16 or 17 reads no level id: refused.
   - P = store u16 `+0x2e0`: no descriptor, not in the EEPROM. Only the power loop `0x08048558` writes it: 100 in receive (`0x0804863e`, `0x08048c8c`, with tune `ts+0x142` and `ts+0x5b0` both 0), up by 1 or 2 from measured against target power while keyed (`0x0804883c`, `0x08048946`), clamped 0-100 (`0x0804895e`); the loop rewrites 0x36 when P changes (`0x08048c64`). High for the code. Inference, medium-high: at each key-up P is the receive value, 100. In tune or with `ts+0x5b0` set the value (`0x08048d0e` for FM) was not read.
2. **0x43**: `0x0805f454`'s table (bytes 02 08 0e 14 at `0x0805f460`): arg 1 0x4048, 2 0x3028, 3 0x205C, 4 0x2028. Its one caller, the FM transmit-on `0x0805f560`, passes 2; V3.7.7 the same (`0x0805f5a4`, called at `0x0805f6b2` with 2, the same table). High. The stock picks no bandwidth here: FM from 28 MHz always sends 0x3028. What words 1, 3, 4 mean: not decoded.
3. **Mode 6**: `0x0804552c` is UHSDR's `RadioManagement_IsTxAtZeroIF`: 1 for mode 2 (CW) and for mode 6 (DIGI) with `ts+0x1a6` (the digital mode) 1 or 2 (FreeDV, RTTY), else 0. High. So DIGI keys the IF way as SSB, CLK2's offset 0 at zero IF. Ours's `IsTxAtZeroIF` also counts BPSK, which our DSP sends at zero IF: CLK2 follows our DSP, as before.
4. **SAM**: UHSDR transmits nothing in SAM (`RadioManagement_TxPermitted`, `RadioManagement_Tune` and the TX processor leave it out). The stock's SAM: not read (inferred the same, as it keeps UHSDR's code).

## Done
- Main 08c1589e: `txc_fm_pa36` (the rule of 1), `TXC_FM_BW43` 0x3028, `TXC_FM_PA_PCT` 100, mode `TXC_DIGI` with SSB's rules (IF, `TXC_NK_IQ` when the exciter isn't known); `eepromcal_fm_pa_levels` reads ids 521-523, 532-544 (read only; above 7 or 0xFFFF unset). Tests: DIGI as SSB, SAM refused, 0x36 on made-up levels, FM 29.6 keying 0xFF94 and 0x3028; the levels' ids, short and bad args.
- Fork bd1e19d9: the TX glue maps DIGI, gives 0x43 0x3028 and 0x36 from the band's level (refused in tune or when not held); the calibration glue reads the levels at start (all unset until read). RTTY and PSK send their sideband inverted on a plain exciter, as SSB (`tx_processor.c`).
- Defaults chosen: P 100 at key-up; no level for k 16-17.

## Still refused
SAM (no TX in UHSDR); FM from 28 MHz in tune, with the band's level unset, or a tone outside the table. The stock's loop that trims P while keyed: copied in txc-fm-digi-2 below. FreeDV's TX sideband and the USB IQ source (DIGIQ) were not read: neither follows the plain-exciter inversion, as before for SSB.

## Key-up plan (coordinator, lowest power, antenna through the ATU)
1. 10 m FM 29.600 MHz, no tone, step 1 (0.8 W target), PTT 2 s: expect 0x36 = 0xFF90 at key-up (level 0), then rising by one level at most per few readings while the meter is under 0.8 x 34 / 480 W; unkey at once if the meter passes 1 W or 0x36 passes the 10 m level (ids 521-523/532-544, read first). Then step 5, then the stock at setting 1 for the meter.
2. DIGI RTTY on 40 m (7.080 MHz): on a receiver, the signal on the sideband the menu names (USB or LSB), at the dial plus or minus its audio tone.

## Checks
Host on 08c1589e: test_txcarrier ok, test_eepromcal ok (0 failures), test_txsweep 160374 checks, 0 failures. On fork bd1e19d9, main 08c1589e: `both` rc 0 (bootloader 5 warnings, firmware 38, baseline 38); `firmware-pmr171` rc 0, 36 (36), guards ok, bank 1 73 532 B free; `firmware-pmr171-rx` rc 0, 36 (36), guards ok, bank 1 147 604 B free. No new fork call the panel reaches (panelsim stubs the TX glue, which alone calls `Pmr171EepromCal_FmPaLevel`): no stub.

## Docs out of date
`docs/reports/txc-cw-tone.md` item 4, `tx-carrier.md` line 17 (these refusals), `docs/stock-firmware.md` on `+0x2e0` and `0x0805f454`, `setup-trace.md` rows 521-544 ("unknown").

## txc-fm-digi-2 (10 Dec 2026): the power loop for FM from 28 MHz
- Stock loop read (listings outside the repository): FM branch `0x08048a2e` (modes 2, 5, 6), HF (`0x0804ee70` false), 20 W range (`ts+0x128` 0). Target W = setting `+0x2df` (`0x080485a6`, 0-20 W); measured = swrm forward W (+8) x 16 x 30 / 34 (`0x080488a0`-`0x080488ca`); no change at measured <= 0.1 or error <= 10 % (`0x08048764`-`0x08048788`, 0.1 at `0x08048860`); step only past 20 % (0.2 at `0x08048ba0`): +1/-1, +2/-2 above 5 (`0x08048a86`, `0x08048acc`, `0x08048b34`, `0x08048b90`); P above 99 -> 100 under target (`0x08048ad6`); lowering never under 10 (`0x08048b40`); clamp 0-100 (`0x0804d6d2` at `0x08048ae8`). High for the code.
- Not copied, a gate for the coordinator: the stock trims only when variant A (`+0x5cf`) is 2 or less (`0x08048736`, `bhi` to `0x08048bc2`); above 2 its P stays 100 keyed. Ours trims on every variant. This unit's A: not read here.
- Done, main b624e429 (`txc_fmpl_step`, `txc_fmpl_target_w`: step x 20 / 25 W, the stock's setting being 1.25 of our steps; `txc_fmpl_meas_w`), fork 10ce1fb1 (glue: P at key-up `TXC_FMPL_START` 10; one step per new forward reading from the meters glue, on the step set now; 0x36 rewritten keyed when its value changes, a failed write keeps P; the loop stops as the unkey begins), panelsim stub 19793296.
- The improvement: P starts at 10, the loop's own floor; the loop holds no watts-per-P model and the levels' watts aren't known, so it can't be worked backwards; level x 10 / 100 is 0 for every level 0-7, so every step begins at the lowest level and climbs 1 or 2 per reading. Ours also holds on a stale or not-a-number reading; a step outside 1-25 lowers P.
- Not known: the stock's call rate of the loop (its callers weren't traced); ours steps once per averaged forward result. Whether the x 16 x 30 / 34 measure reads high or low against true watts is not known: if high, the loop settles under the step's watts (it errs low).
- Tests (made-up readings, test_txcarrier): settles within 20 % from below and above, never past the band's level (P at most 100), starts at level 0, holds on a missing, stale or near-zero reading, lowers to the floor, raises by 1 or 2. Each loop line taken out (11 mutants, outside the repository) failed a test.
- Checks on main 19793296, fork 10ce1fb1: test_txcarrier ok, test_txsweep 160374 checks, 0 failures. `both` rc 0 (bootloader 5 warnings, firmware 38, baseline 38); `firmware-pmr171` rc 0, 36 (36), guards ok, bank 1 72 920 B free; `firmware-pmr171-rx` rc 0, 36 (36), guards ok, bank 1 147 140 B free. Not run: `make check test`, panelsim (the coordinator's).
- Docs out of date: `docs/stock-firmware.md` on `+0x2e0` and the loop; `tx-power-plan.md` if it lists the loop as not copied.

## txc-fm-digi-3
test_txc_glue didn't build: the glue's new calls had no stubs. Added `Pmr171EepromCal_Plan/BandIndex/FmPaLevel`, `EEPROMCAL_PLAN_*` and `RadioManagement_PowerStepSet` to `firmware/test/txcglue_stub/` and the test (values set by the test), and one block: FM from 145 MHz takes the level from `FmPaLevel(BandIndex(dial))` (6, then 2, then -1 not held refused; ITU flag from the plan, model b). No firmware code changed.
Result: see the last line of this section (the full `make -k -s test` took over 15 min under load).
