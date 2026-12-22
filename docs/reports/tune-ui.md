# tune-ui: the SWR sweep keyed in CW, and the T's colour while a carrier is keyed (16 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/tune-ui.md`. Branch `tune-ui`: `tuner-cw-carrier` (#27) with `train-1` (#63, which holds #41) merged in; base eff19089.

## 1. The SWR sweep in CW, as the stock (commit 14796bf5)
- The stock keys the sweep through the tune's helper (`0x08057234`, `docs/stock-firmware.md`): CW, the mode put back after, so an HF key-up holds the strobe low. Ours cleared the TX switch's `cw` during a sweep's scan, so a sweep pulsed the strobe.
- `pmr171_txswitch_glue.c`: `cw = ts.dmod_mode == DEMOD_CW` (the `&& !Pmr171SwrSweep_Scan()` dropped); its comment and `txswitch.h`'s `TXSW_SRC_CW` say the tune and the sweep key in CW, as the stock.
- `firmware/swrsweep`: `sws_cw_step`, the decision the glue runs each tick: set CW (then key) at the sweep's first key-up; put the user's mode back once the sweep has ended, by any end, and the radio is out of TX; nothing otherwise. Later key-ups of the same sweep find CW set.
- `pmr171_swrsweep_glue.c`, as the tune does it: the mode, sides, filter and dial kept with the tuner's keeper (`tun_mode_arm`/`take`/`give`) and set with the tuner glue's `radio_set`/`radio_now`, now `Pmr171Tuner_RadioSet`/`RadioNow` (shared, `!PMR171_RX_ONLY` only). CW is set in the key-up's own tick, at the point's dial. The dial comes back to where the sweep started. The point check asks the TX policy in CW (`check` passes `DEMOD_CW`), as the tune's. A sweep ended by PTT clears `ts.ptt_req`. `Pmr171SwrSweep_CwHeld` refuses PTT (`radio_management.c`, beside the tune's) and holds FT8's restore (`pmr171_uiapps_glue.c`) while CW is set. `Pmr171SwrSweep_PowerOff`, called first in `Pmr171Tuner_PowerOff`, ends a sweep in the middle unkeyed and puts the mode back before the save. A new sweep started before the mode came back keeps the first sweep's saved mode.
- Protections unchanged: the SWR trip's skip is still `swr_scan` (keyed by the sweep only); the watt and temperature trips, the TX timer and the key cap still stop the sweep; the power level is still the lowest step. Only the mode at the key-up and the strobe changed.

## 2. The T while a carrier is keyed (commit 14796bf5)
- The stock (`0x08050d00`, read again with `tools/stock-ana.sh`): with `ts+0x142` 1, the T colour is `0xff`, else green `0xff00` or grey (a literal). The colour goes to `0x080982b0`, a jump to `0x0809f4d4`, which calls through a pointer held in RAM (set at run time). So the conversion is not reachable by a static read of that path. A search for the usual divide-by-255 constant found nothing. **The colour order is not settled**: red in emWin's default 0xBBGGRR, blue read as ours' 0xRRGGBB.
- So no colour was picked on evidence. `MV_TUN_KEYED` (`mainview.h`) holds the stock's value word for word, `0x0000ff`: in ours' 0xRRGGBB that shows blue. It is the one constant to change once a photo of the stock's screen during a tune, or a trace of emWin's conversion (the device's colour API, through `0x24001090`'s table), settles it.
- `tuner.h`: `TUN_ICON_KEYED` and `tun_icon_tx(t, on, keyed)`: keyed whatever `on` is, none with no tuner, else `tun_icon`. `Pmr171Tuner_Icon` returns it while `ts.tune` and TX (the stock's `ts+0x142`: a tune or a sweep carrier, both keyed by the stock's helper and its toggle `0x08050d6c`, which redraws the T). `mv_tuner_rgb(5)` is `MV_TUN_KEYED`. The main view's poll redraws the T when the icon changes; no panelsim scene changed.

## Tests (on 14796bf5)
- `test_swrsweep` 76 checks, 0 failed: new `test_cw_mode`. A whole sweep keys in CW at every keyed tick (so the TX switch's `cw` holds the strobe low), sets the mode once and puts it back once. An SWR trip report leaves it keyed in CW. A watt trip and a temperature trip stop it with the mode back. A PTT stop in TX holds CW until the first RX tick. A second sweep before the mode came back never saves CW.
- `test_tuner` 1161 checks, 0 failed: `tun_icon_tx` while tuning (keyed, unkeyed), idle (matched, off), keyed with the tuner off, no tuner.
- `test_mainview` 0 failed: `mv_tuner_rgb(5)` is `MV_TUN_KEYED` and not white; 6 is none (was 5).
- Before the fix: the new checks don't build (no `sws_cw_step`, `tun_icon_tx`, `MV_TUN_KEYED`). No mutation run.
- Not host-testable: the glue's order inside one tick, the strobe on the radio.
- Firmware: `tools/build-uhsdr.sh firmware-pmr171` on 14796bf5 (with the lock): rc=0, errors=0, warnings=36 (whether any are new: not checked); flash guard 59 checks, 0 failed; then **layout FAIL**: bank 1 65156 B free, 380 B under the 65536 floor (image ends at 0x080f017c). Log outside the repository.
- Bank 1 free: ours (14796bf5) 65156 B. The base (eff19089) alone: not known: not built (one build in the brief), and the merge-check log of train-1 2396b7de (pass, 10:26 UTC) records no figure. So whether this change alone takes the image under the floor is not known; #64 (the floor's fix) is not on this branch. Next: build the base, or rebuild once #64 merges.

## Not done, not known
- The full host suite, `firmware-pmr171-rx` and panelsim were not run (the brief's one build). The receive image has stubs for `Pmr171SwrSweep_CwHeld` and `Pmr171SwrSweep_PowerOff`. Panelsim links the changed glue and `radio_management.c`: its build is not checked.
- Whether the stock puts the mode back after each sweep point or after the whole sweep: not read. Ours keeps CW for the whole sweep, so the mode doesn't change between points.

## Next
- Owner, at the radio: a sweep from USB, then LSB. Check that the mode, side, filter and dial come back, and that PTT during and right after the sweep keys nothing. Also the T's colour in the stock during a tune (photo): it settles `MV_TUN_KEYED`.

## Round 2: Aram's review of ba5be6af (commit 126de61c; master merged in c0184b15, no conflicts)
1. Blocking, a sweep refused at its first point: the glue now moves both ends inward by `sws_cw_margin_hz(sidetone)`, the larger of the sidetone and 750 Hz plus CW's 200 Hz span (`txp_mode_span`), as the policy checks a CW key-up. Test `test_edges` (test_swrsweep): US, regional, 20 m with the glue's CW check: refused at point 0 without the inset (ba5be6af's behaviour), all 59 points with it (14000950 to 14349050 Hz). A 160 m or 40 m case needs the real filter selection, which this test doesn't link; not covered.
2. Start while in TX: `sws_may_start` returns SWS_ERR_TX ("Radio in TX") when `ts.txrx_mode == TRX_MODE_TX`; the glue asks it before anything else but the stop. Test: `test_edges`, in TX refused, RX idle allowed.
3. Minor, power-off: `sws_halt` stops the engine (stop SWS_STOP_KEY), so a later Start is allowed. Test: `test_edges`, halted, new start OK.
The new tests don't build against ba5be6af's engine (the functions are new). The glue itself still has no host test.
Tests on 126de61c: test_swrsweep 88 checks, 0 failed. Build `firmware-pmr171` on 126de61c: rc=0, errors 0; bank 1 109600 B free; layout ok.

## Round 3: Aram's review of d23951bc (17 Dec 2026)
- #68 merged in first (214fc5e0, master at 104 commits ahead, 2 conflicts): `pmr171_tuner_glue.c` keeps both #68's `!rly_busy()` key-up check after `apply()` and this branch's CW-and-key-up block; `test_tuner.c` keeps both sets of tests.
- 1 (d4b8207a): `sws_in_t.tx_other` (in TX, not keyed by the sweep: VOX, a beacon, CAT, a dit); `sws_tick` ends the sweep with `SWS_STOP_PTT` on it before any key-up, as #69 does for the tuner. Glue: `.tx_other = TX && !ts.tune`. Test `test_review2`: TX by another source at the tune tick and at the key-up tick ends the sweep with no key-up; without it, it keys at tick 2.
- 2 (d4b8207a): `sws_cfg_fit` moves the inset range's ends to what the policy allows (a 256-step grid, then to the hertz at each end, the first allowed run only); the glue calls it after the inset. Nothing allowed leaves the range as it was, so point 0 still says why. Every point is still checked as it is tuned. Test: every band of `uk_bands`, every region and TX range, inset, fit and start as the glue does, with each band's own filter row selection: all 234 sweep every point.
- Both tests fail to build on d23951bc (no `tx_other`, no `sws_cfg_fit`); not run against the old behaviour otherwise.
- A gap inside the allowed range (US 60 m channels) ends the fitted range at the first channel; skipping refused points was not done.
- The fit's start-up cost on the radio (up to about 270 policy checks, each five in CW) is not measured.
- Tests on d4b8207a: test_swrsweep 565 checks, 0 failed; test_tuner 1520 checks, 0 failed.
- Next: the coordinator reads the firmware-pmr171 build log (below) and posts the result.

## Batch carry (22 Dec 2026)
- b49d1b3f: #27's head 4e1a59fc merged in. It holds base 3155ab50 and a newer copy of the #27 commits this branch was built on, so it was merged instead of the base first. Conflicts: the Makefile's test_swrsweep takes both sides' sources; `swrsweep.h`, `test_swrsweep.c` and the sweep glue's includes keep both sides; the sweep glue's key-up keeps the CW step and #251's Pmr171ChanUi_FreqMoved; `tuner.h` keeps tun_icon_tx and the base's tun_swr_trip_held comment; the tuner glue's key-up takes the base's rly_quiet(); `test_mainview.c` keeps icon 5 as the keyed colour and adds #233's AT check; `test_tuner.c` keeps test_rly_rows and drops a second copy of tk().
- test_tuner_glue did not link on 16328a1c (the power-off calls Pmr171SwrSweep_PowerOff, with no stub): a stub added in the merge.
- Tests on b49d1b3f: test_tuner 2017 checks, 0 failed; test_tuner_glue 102 checks, 0 failed; test_tune_glue 0 failed; test_swrsweep 815 checks, 0 failed; test_txprotect ok; test_mainview 0 failed. Clean against every batch member, #66 at 145b00eb included. Firmware build: queued in the coordinator's build queue after this commit, result not known yet.
- Dry run on base 3155ab50 (22 Dec 2026): batches 2 and 3, then #260 #277 #208 #214 #66 (145b00eb) #233 #102 #35 #27 #74 (b49d1b3f), each merged on the one before: 48 in, none left out (tree 3902e2bf).
- This push needs Aram's approval again.
