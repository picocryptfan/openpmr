# tune-keyed-band: can the frequency move while a tune carrier is keyed (21 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/tune-keyed-band.md`. Branch `tune-keyed-band` from master 1e030df4. No radio.

## Finding: yes, the front panel's dial keys move it while keyed
Every main-loop frequency change goes through `RadioManagement_ChangeFrequency` (`uhsdr/mchf-eclipse/drivers/ui/radio_management.c:984`). Keyed, it unkeys on a move the TX policy refuses or one off the key-up's TX switch band (:992), puts the dial back on a move that would switch a filter relay (:1030), and lets any other move go on, still keyed. So a move inside the key-up's filter changes the carrier's frequency while `ts.tune` is keyed, and the tuner core never saw it (the glue passed `.hz = 0` in TX, `pmr171_tuner_glue.c:441` before this change).

Paths that write the dial, and whether they are refused while keyed (file:line under `uhsdr/mchf-eclipse/drivers/`; confidence from reading the code, not run on the radio):

| Path | Where | Keyed |
|---|---|---|
| Knob | `ui/ui_driver.c:3810-3813` | refused (RX only) |
| Link's knob steps | `ui/ui_driver.c:3779` | refused (RX only) |
| BAND keys, band change | `ui/ui_driver.c:3714`; BAND hold `:7682` | refused |
| Front panel LEFT/RIGHT, TUNE10/TUNE100, typed frequency, band list pick | `pmr171/pmr171_uikeys_glue.c:903, 908-909, 912`; `band_to` `:263` skips only the band memory in TX (`:272`, `:289`), then `tune_to` `:191-196` writes `df.tune_new` and retunes with no TX check | **moves while keyed** (inside the filter) |
| Key route while keyed | `pmr171/pmr171_uikeys_glue.c:1022`: `tx_watch` ends only the DOT hold's carrier, then `apply()` `:1052` | keys act during a tuner tune |
| Hand mic keys | `pmr171/pmr171_uikeys_glue.c:183`: not read in TX | refused |
| CAT set frequency | `pmr171/pmr171_cat_glue.c:251` | refused |
| CAT VFO swap, CAT band | `pmr171/pmr171_cat_glue.c:305`, `:767` | refused |
| Link STATE_SET (RX/TX frequency) | `pmr171/pmr171_oproto_glue.c:402`, `firmware/opctl/opctl.c:263` (`!ptt && !tx && !tx_req`) | refused |
| Satellite tracking | `pmr171/pmr171_sat_glue.c:231` | refused (waits for receive) |
| Channel scan | `pmr171/pmr171_chanui_glue.c:365` | refused |
| FT8 back | `pmr171/pmr171_uiapps_glue.c:2670` | refused |
| SWR sweep | `pmr171/pmr171_swrsweep_glue.c:93`; a running sweep stops the tune (`pmr171_tuner_glue.c`, `stop_key`) | ends the tune |
| Not checked for a TX refusal | channel recall `pmr171/pmr171_chanui_glue.c:220, 222`; mode key `pmr171/pmr171_modekey_glue.c:234`; `cat/cat_driver.c:795, 1064` (FT-817 driver); `ui/ui_driver.c:7097, 7255`; `ui/lcd/ui_spectrum.c:2454`; `ui/ui_vkeybrd.c:391, 663` | each still meets `ChangeFrequency`'s TX branch; the fix below covers them whatever they do |

## Fix (commit c85c66ab)
1. `tun_in_t` gains `keyed_hz` (`firmware/tuner/tuner.h`): the carrier's frequency while keyed, 0 not given. The glue passes `.keyed_hz = keyed ? hz : 0u` (`hz` is `tx_hz()`, `keyed` is `TX && ts.tune`).
2. `tun_tick` (`firmware/tuner/tuner.c`, after the fix-133-13 line) ends the tune with `end_abort(t, TUN_RES_STOP)` when keyed and `keyed_hz` is more than `tun_reach_hz(t, t->hz)` from the tune's start: the core's normal stop ("Tune stopped"), carrier off the same tick, no match stored, relays to bypass as for any stop (`docs/reports/tune-power.md`, fix-133-13 item 1). Within the reach the tune goes on: a CW offset or a small step is not a move off the match.
3. Kept: `.hz` stays 0 in TX, so fix-133-13's exact gap compare never runs while keyed. Its reason is not written in `docs/reports/tune-power.md` (fix-133-13) or the code comments; what the code shows: while keyed, `df.tune_new` holds the dial plus the XIT put on the air at key-up (`radio_management.c:1491-1496`) and `tx_hz()` leaves `Pmr171UiKeys_XitHz()` out, so an exact compare in TX would depend on that bookkeeping. The new check uses the reach instead of an exact compare.

## Defaults chosen
- The threshold is the layout's reach (`reach_ppm`, 5000 by default, `tuner.c:26`: 35.5 kHz at 7.1 MHz), the brief's "the core's own reach"; the end reason is `TUN_RES_STOP`, as the gap's.
- The relays go to bypass (the core's stop), not back to the band's stored match: the brief named both "the core's normal stop" and "relays back to the band's state"; this follows the core's stop. A recall afterwards is the tick's usual one.

## Tests (on c85c66ab)
- test_tuner: 1322 checks, 0 failed. New block "keyed move" (`firmware/test/test_tuner.c`, before "lowest power never came"): keyed at 7.1006 and 7.135 MHz ends as a run without the input; 7.136 and 7.000 MHz end at the first keyed tick with `TUN_RES_STOP`, no key-up after, no match stored. With the new core check turned off: 2 failed (rows 3 and 4, test_tuner.c:1117, "keyed ticks 960, result 1").
- test_tune_glue: 0 failed.
- Firmware: not built. `tools/build-uhsdr.sh firmware-pmr171` on c85c66ab, started 13:09 UTC, waited the whole time on a merge check running in another worktree ("waiting: a merge check is running (at most 25 min)"); stopped at 13:19 UTC before its build started, as the call budget was out.

## Docs out of date
None found by name; the tester guide was not searched for a line on dial keys during a tune.

## Aram's question (#226, 21 Dec 13:22 UTC): exact compare while keyed (5aee286d tests, 3ad1634c fix)
Trace of the `hz` the glue passes, nothing moved (Fix item 3 above is replaced by this):
- Both ways `hz = tx_hz()` (`pmr171_tuner_glue.c:185-189,401`): `tun_tx_hz(RadioManagement_GetTXDialFrequency(), TX, XIT, 0)` then plus `Pmr171TxCarrier_CwOffset(dial)`. `tun_tx_hz` adds XIT only when not in TX (`tuner.c:896-899`).
- Gap (the tune starts there, `t->hz`, `glue:411`): `GetTXDialFrequency` is split's TX VFO or `df.tune_new` (`radio_management.c:1203-1222`), plus XIT.
- Keyed: `GetTXDialFrequency` is `df.tune_new` (`radio_management.c:1226`), which the key-up set to `Pmr171Tune_Clamp(TX VFO or dial + XIT)` (`radio_management.c:1468-1498`, `df.tune_new = tune_new` at 1716, `ts.txrx_mode` only at 1830). `tx_hz` then adds no XIT. Same figure.
- CW offset: `txc_cw_offset` returns 0 in every mode (`firmware/txcarrier/txcarrier.c:113-119`, cw-fix: the carrier on the dial). The `tune` flag `txc_fill` sets (`pmr171_txcarrier_glue.c:61`) differs keyed and in a gap, but the offset ignores its input.
- Clamp: 100 kHz-2 GHz (`firmware/rfpath/rfp_tune.c:10-18`); a tune starts only in 1.8-74 MHz (`tuner.c:22`, `tun_start_check`), so it never acts on a tune's frequency.
- RIT: in neither (`radio_management.c:1908`, receive only). No rounding step on the path.
- The tick runs in the main loop after `RadioManagement_HandlePttOnOff` (`ui_driver.c:8340-8343`), so it never sees a half-done key-up.
Result: keyed `hz` equals `t->hz` with nothing moved. `tun_tick` now ends a keyed tune on `in->keyed_hz != t->hz` (`tuner.c:642`), as the gaps do.

Tests: "keyed move" rows now 0 and 7.1 MHz (not moved: run on), 7.100001, 7.1006, 7.136 and 7.0 MHz (end at the first keyed tick); a new check that `tun_tx_hz(txp_tx_hz(dial, xit), keyed, xit)` equals the gap's for XIT -9990 to 9990 Hz. Expected on 5aee286d (old core), not yet seen: rows 7.100001 and 7.1006 fail at "ends at once"; the XIT check passes (it pins the glue's bookkeeping, not the core).
Not run: test_tuner and test_tune_glue were not built, on 5aee286d or 3ad1634c: a merge check (pids 34080 and 4183250, worktree check-115) ran the whole time, and the brief makes builds wait on it. Only `-fsyntax-only` on test_tuner's sources on 3ad1634c: 0 errors, 0 warnings.

## Reply to Aram (for the coordinator to post)
It doesn't differ, so 3ad1634c uses the exact compare while keyed, as in the gaps (tuner.c:642).
Both ways the glue's hz is tx_hz() (pmr171_tuner_glue.c:185-189): the TX dial, XIT added only in receive (tuner.c:896-899), plus the CW offset.
Keyed, df.tune_new already holds the dial plus XIT from the key-up (radio_management.c:1491-1498, 1716), so the figure matches the gap's to the hertz.
The CW offset is 0 in every mode since cw-fix (txcarrier.c:113-119), RIT never enters it, and the key-up's clamp (100 kHz-2 GHz) is outside the tuner's 1.8-74 MHz.
The test now ends a keyed tune on a 1 Hz and a 600 Hz move and runs on when not moved; a new check pins XIT's keyed and gap figures equal (5aee286d).
The comment's "CW offset, rounding" reasons are gone.

## Next
Draft pull request #226. Left: on 3ad1634c, `make -C firmware run-tuner` and the test_tune_glue target, and test_tuner on 5aee286d to see the two rows fail before the fix; then the firmware build `tools/build-uhsdr.sh firmware-pmr171`.
