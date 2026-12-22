# CW meter: why CW read a quarter to a third of the real watts

Job `cw-meter`, branch `fix-cw-meter`, base a299ea5f. Fix commit 45050691. No radio, no firmware build (the coordinator builds).

## 1. What `curve_w` and `peak_fwd_w` are

- `peak_fwd_w` is the key-up record's (TXL3) peak forward: the stock's watts of each meter result, the largest kept (`firmware/meters/meters.c:423-428`, `meters_txlast_reading`). Read per result, while `ts.txrx_mode == TRX_MODE_TX` (`pmr171_meters_glue.c:109`).
- `curve_w` is worked out by the runner, not the firmware: `tools/swd/txrows.py:1085-1093` in `runner-21dec` puts the record's steady forward count through the live curve. Its comment says "as the firmware shows them", but the screen shows each result's watts (`swrm.fwd_pwr = m->pwr.shown_w`, `pmr171_meters_glue.c:105`), not the steady count.
- The steady count is the mean of the key-up's last 8 results (`METERS_TXL_STEADY`, `meters.h:128`; `txl_raw`, `meters.c:395-413` before the fix), every result while the radio is in TX.

## 2. Why CW reads lower than FM

The cause is the break-in time. After a CW key-up's last element, UHSDR stays in TX for the break-in time with the carrier off (`cw_gen.c:709-720`: `break_timer` counts down, then `RadioManagement_Request_TxOff`). The meter results in that time read rest, and they are the last results of the key-up, so they go into the 8-result steady average. FM unkeys at once, so it has no such tail. Same code on the sitting image b46aa7e5 and on master a299ea5f.

What the sitting's records show (40 m row files and `hf-40m.csv`; ratios only):
- CW key-ups read after they ended: the steady count above rest is 0.37 to 0.44 of the peak's. In FM it is 0.94 to 0.98.
- One CW key-up was read while still keyed (key-up 15, 40 results): steady 0.97 of the peak above rest, as in FM. So the carrier was steady while keyed, and only the end pulls the average down. Keying with characters would pull it down while keyed too (Aram's point), so this rules that out at the sitting.
- The curve is square-law in the count above rest, so a count at about 0.4 of the peak gives about a quarter of the watts. That matches the owner / `curve_w` ratios of 3.2 to 5.2.
- The curve at the CW peak count gives owner / curve 1.24 to 1.34 (40 m, steps 9-16), against FM's 1.18 to 1.29. `peak_fwd_w` per owner watt is about the same in CW and FM (owner / `peak_fwd_w` 16 to 19 in both).

Aram's second test radio, CAT PTT with DTR, a steady CW carrier, measured 15.1 to 18.7 W at step 25 on an analyzer, a little above FM on the same image (group message, 08:07 UTC). That fits: real CW watts aren't low; the record's steady figure was.

## 3. Protections

None read the steady count. The steady count goes only into the TXL3 record (`git grep '\.steady\|->steady'` in `firmware` and `uhsdr`: `meters.c` alone). The watt limit, the SWR trip, the tune floor (`Pmr171TxProtect_SwrResult`, `pmr171_meters_glue.c:129`), the tuner (`:131`) and the shown watts (`:105`) read each result. So no protection saw CW at a quarter of its watts.

## 4. Fix (45050691)

- `meters_drive_t` gains `carrier_off` (`meters.h:162-164`). A keyed result with `carrier_off` set counts in `results` but stays out of the steady ring (`meters.c:395-413`, new `ring_n`).
- The glue sets it in CW when the CW generator's last audio block had no carrier: `.carrier_off = ts.dmod_mode == DEMOD_CW && !Pmr171TxCarrier_CwSignal()` (`pmr171_meters_glue.c:116`). `Pmr171TxCarrier_CwSignal` returns the `signal_active` that `Pmr171TxCarrier_CwTx` already gets for each block (`pmr171_txcarrier_glue.c`). Panelsim stub returns 1.
- Default chosen: with keyed characters, the steady count is now the last 8 key-down results, not the last 8 results. Other modes are unchanged (`carrier_off` is false). FM's curve is unchanged.
- Test `test_txlast_cw_hang` (`firmware/test/test_meters.c`): the same counts (40 results at one carrier level, then 5 at rest) fed as FM, as CW with the hang marked, and as CW unmarked. FM and marked CW give the same steady count; unmarked gives (3 x carrier + 5 x rest) / 8. Red before: the test against base `meters.c` with the new header gives "FAIL test/test_meters.c:646: CW, hang marked: steady ... FM's ...", "meters: FAIL (1 failures)". Green on 45050691: "meters: ok (0 failures)"; `test_tune_glue`: "0 failed" (it cuts a line from the meters glue).
- Not done here: the firmware build (the glue and txcarrier changes are compiled only there) and panelsim.

## 5. FM's 20 to 25 %

The data don't separate "the owner's meter reads high" from "this radio differs from Aram's". Owner / `curve_w` in FM is 1.18 to 1.29 with no trend by band (160 m to 12 m), step (15 to 25) or SWR (1.34 to 1.57): a constant factor, which either cause would give. Aram's ±6 % was on master's curve; whether the sitting image's live curve equals master's (#198) was not checked here. What would settle it: one meter on both radios, Aram's analyzer on this radio or the owner's meter on Aram's.

## To confirm on the radio

1. CW key-up at step 25 into the owner's tuner on 40 m, ended normally: the runner's `curve_w` now within the FM ratio (owner / curve about 1.2 to 1.3), steady count above rest about 0.95 of the peak's.
2. The radio's screen in CW while keyed against the owner's meter (never recorded at the sitting) and, from Aram, the shown CW watts against his analyzer.
3. FM key-ups give the same steady count as before (no change expected).

## Next

The coordinator builds the firmware (`tools/build-uhsdr.sh firmware-pmr171`) and panelsim; runner's comment at `txrows.py:1085` ("as the firmware shows them") is out of date for ended CW key-ups on older images.
