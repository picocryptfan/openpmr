# Report: chan-recall-mode (a recalled channel came up in the wrong mode)

Branch `chan-recall-mode`, from master 6f8ae341. Found by Aram on #72 (code only); no radio used.

## The fault
`recall()` in `pmr171_chanui_glue.c` set the mode before `df.tune_new`, through `set_mode()`, which asks
`RadioManagement_IsApplicableDemodMode()`. Under the LSB/USB auto-select (default: on, 60 m aside) that
judges LSB or USB by the old dial and refuses the other; its AM, CW, DIGI and FM checks are the mode
key's skips. A refused mode leaves the old one, so a TX on the channel went out in it. `restore_vfo()`
(leaving the channels) and the memory scan's retune had the same order. DIGI's side was set by the
auto-select from the old dial too (a 14.074 MHz DIGI channel came up DI-L from 7.1 MHz).

## Recall paths found
- Channel list enter and recall keys (`act()`: CUI_A_ENTER, CUI_A_RECALL); CAT 0x42 (`Pmr171ChanUi_CatMode`)
  goes through the same `act()`.
- Memory scan: `scan_tick()` retune and its stop recall.
- Leaving the channels: `restore_vfo()`.
- The operator protocol only reads channels (`memmap_chan_get`); it recalls none.

## Fix (commit in the PR)
- `set_mode()` sets the mode, CW side and DIGI side exactly, with no auto-select or mode-skip check;
  FM still needs the I/Q shift (`ts.iq_freq_mode` off leaves the mode; whether that can happen on the
  PMR-171 is not known).
- `recall()`, `restore_vfo()` and the scan set `df.tune_new` first, then the mode.
- `save_vfo()` keeps `ts.digi_lsb`, so leaving the channels restores DI-L or DI-U as it was.

Round 2, Aram's review of 28fff6a3 (fix-98-1, commit 201495d6):
1. FM channel with Settings' "Freq. translation" off (it is offered off in every mode but AM, SAM and FM):
   `recall()` refuses the whole channel with a note before the dial moves; both scans skip such a channel
   (`scan_mem()` for the memory scan, `scan_prio()` for the priority channel).
2. DIGI channel while RTTY or PSK is on: the side in use is kept; plain DIGI comes up USB.
3. Band scan: a retune whose mode differs from the radio's sets the target's mode, so an FM priority
   channel comes up FM and the band comes back in its own mode. A SAM band scan stays SAM while stepping.

## Defaults chosen
- A DIGI channel (the record holds no side): from another mode, plain DIGI's own pick (master's sb-digi,
  `Pmr171ModeKey_DigiStart`, USB when none is saved); with RTTY, PSK or plain DIGI on, the side in use is kept.
  Round 2 made plain DIGI always USB; the carry (below) takes sb-digi.
- Mode skips (AM, CW, DIGI, FM off for the mode key) no longer stop a recall: the saved mode wins.

## Tests
`firmware/test/test_chanrecall_glue.c` (target `build/test_chanrecall_glue`, in `make test`): cuts the
real `set_mode`, `set_cat_mode`, `recall`, `restore_vfo` out of the glue and the real
`RadioManagement_IsApplicableDemodMode` and `RadioManagement_SSB_AutoSideBand` out of
`radio_management.c`. 12 checks: 7.1 LSB from 145 FM and from 14.2 USB; 14.2 USB from 7.1 LSB; 3.6 USB
under auto ON; FM with FM off for the mode key; CW-L, AM and DIGI with mode skips; DIGI side from a
7.1 dial; a split channel; `restore_vfo` to USB and to DI-L. On master's glue all 12 fail; on the fix,
all pass.

Round 2 adds `fm_refused`, `scan_mem`, `scan_prio`, `mode_to_cat` and `scan_tick` to the cut
(`scan_step` stubbed), and 11 checks: the dial when the mode is set (fails with the mode put before the
frequency again); case 1 in `recall()` and both scan filters; case 2 with RTTY and plain DIGI; case 3,
LSB band scan to an FM priority channel and back, and SAM kept. On 28fff6a3's glue the case 1 recall,
case 2 and case 3 checks fail (the scan filter checks don't build there: the functions are new); on
201495d6 all pass (`build/test_chanrecall_glue`: ok).
No full host suite run (the merge-check queue runs it).

## test.11
test.11 (`v1.0-beta1-test.11`, eaf48bce4) has the same fault: for the known-bugs list.

## Carry, 22 Dec 2026 (#315 folded in)
Rule kept: #98's `set_mode_sides`. #315's `cat_mode_applies` (CAT 0x0A and the link) applies LSB, USB and AM always, FM with the I/Q shift, and CW, DIGI and SAM only when `RadioManagement_IsApplicableDemodMode` allows; for CW and DIGI that is the Mode key's skip list (`demod_mode_disable`, set from the virtual keyboard), so a CW or DIGI channel would stay in the old mode while the user hides that mode from the Mode key, though the radio runs it. #98's rule refuses only FM without the I/Q shift (an FM, WFM, packet or DMR channel, refused whole before the dial moves) and sets every other mode and side exactly.
Merges (merge commits, on base 3155ab50): #98 at 807dcb93 conflicted with master itself (Makefile, glue), with #129 (Makefile) and with #251, #260 and #277 (glue; #277 holds both). Merged #129 18b7a6dc (clean, 72cbc9be), #277 1c22b667 (ee6119e1), then #214 6b2521f6 (f37814ef: the Makefile test line), which conflicted with that head.
Glue: #260/#277's structure kept (`apply_named`, `recall_body`, `own_mode`, `vfo_own`, `scan_retune`); #98's `saved`, `save_vfo`, `restore_vfo` and `recall()` dropped (`vfo_own` keeps `digi_lsb` and the DIGI codec). `set_mode()` goes through `set_mode_sides`, so `own_mode()` sets the VFO's side exactly. `recall_body` sets the frequency before the mode; W_HERE and W_RESTORE keep #277's order (the frequency after the mode, for the CW shift). `apply_named` refuses an FM channel without the I/Q shift before anything moves (a note, the request cleared). The memory scan and the priority channel use `scan_mem`/`scan_prio`. `scan_retune` and a band look's return (the stop's W_HERE) set the mode when it differs from the radio's (#98 round 2, case 3).
Tests, host, built and run on the final head: test_modeset_glue ok (0 failed): #315's cases, its CW case reversed (CW and DIGI hidden from the Mode key still apply) and a DIGI case added; 7 of these 9 checks fail on master's glue (FM, AM, LSB, USB, the VFO's FM, CW, DIGI). test_chanrecall_glue ok: ported to `recall_body`, `own_mode` and `scan_retune` (`recall()` and `restore_vfo()` in the test mirror `apply_named`'s W_FULL and W_RESTORE; `Pmr171ModeKey_DigiStart` stubbed as the pick), the plain-DIGI-on case now expects its side kept (sb-digi) and a case into plain DIGI added. test_chanui_keyed 0 failed (`fm_refused` stubbed false there; its "band scan's look" failed until the look's return took the band's mode). test_chanui 0 failed. Not run by a host test: `apply_named`'s refusal branch itself.
Firmware: earlier rounds 201495d6 rc=0, warnings=36, errors=0. The carry's build is queued with #108's head (its report).

## Not changed
- `RadioManagement_SetDemodMode()` can move the dial by the sidetone ("CW Shift Keeps Signal"): #108 sets the dial again.
- AM ignores the translation setting. CAT 0x0A and the link keep `cat_mode_applies`: there the Mode-key skips still block CW and DIGI.

## Next
Aram's re-review of the new head; the dry run of the chain is in `docs/reports/chan-recall-2.md`.
