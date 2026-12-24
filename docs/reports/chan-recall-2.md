# chan-recall-2: Aram's #98 follow-ups

Branch `chan-recall-2`, on #98's head bda13e77. Host tests only; no radio.

## Done (6bf284ba)

All in `pmr171_chanui_glue.c`, each with checks in `firmware/test/test_chanrecall_glue.c`.

1. UP, DOWN and the knob while keyed. `act()` now holds a recall, a channel entry or a VFO restore while TX is requested or on (`ts.ptt_req` or `TRX_MODE_TX`), in `tx_held`, the hold the list close already used. `tx_release()` does it once the radio is back in RX, on the channel the knob ended on. Nothing changes the frequency or mode on the air. Checks at lines 176-189.
2. An RTTY or PSK band scan through an FM priority channel. `scan_begin()` keeps the scan's own mode, side and DIGI codec (`scan_own_save()`); a band step goes back to them, and only a priority channel (`o.on_prio`) takes its record's mode. A SAM scan comes back as SAM the same way. Checks at lines 191-200.
3. `save_vfo()` keeps `digital_mode`, and `restore_vfo()` puts it back through `set_mode_dig()`, which turns the old codec off first, as the mode key does. Checks at lines 202-207.
4. The CW shift: `recall()`, `restore_vfo()` and the scan set the dial once more after the mode. Checks at lines 209-220.

## Before the fix

The new checks were run against copies of the new glue with one fix undone at a time: fix 1 undone fails lines 178, 180, 182 and 185; fix 2 fails 195 and 200; fix 3 fails 203, 205 and 207; fix 4 fails 211, 214 and 219. Against bda13e77's glue itself the test doesn't build, since `act()`, `keyed()` and `scan_own_save()` aren't there.

## Choices

- A recall turned to while keyed is held, not dropped: the channel shown stays the channel the radio goes to at RX, as the existing list close does.
- A band scan's priority channel whose record mode matches the scan's is given the record's mode (for DIGI, RTTY or PSK stays on, as a recall keeps it).
- Two existing scan checks gained `scan_own_save()` and `.on_prio = 1`, so the stubbed `scan_step()` says what `scan.c` says on a priority visit (`o->on_prio`, scan.c line 117). Their assertions are unchanged.

## Not done or not known

- `pmr171_decoder` (the mode key's decoder) isn't touched when the codec comes back; whether the RTTY or PSK decoder needs restarting after a scan or a VFO restore is not known. A radio receive test with RTTY would settle it.
- Not tried on a radio.

## Tests on 6bf284ba

- test_chanrecall_glue: ok. It is the only test that cuts from this glue file.
- Firmware build (`tools/build-uhsdr.sh firmware-pmr171`): see Next.

## Round 2: Aram's review of #108 (17 Dec 2026)

1. Merge of #98 as approved (807dcb93): commit 59f3ee3c, conflicts in the glue and the Makefile, both resolved. `set_mode_dig()` now calls `set_mode_sides()` with the saved RTTY/PSK side; `set_mode()` takes two arguments as in #98; the Makefile's function list holds both sets of names (`mode_to_cat` left out: nothing in the test uses it, and -Werror refuses it unused). test_chanrecall_glue passed on the merge.
2. VFO lost after A/B in TX then BAND held: commit c77806a0. The key queue skips `save_vfo()` while a LEAVE waits for RX, and the TX list close no longer stores a DRAW over a waiting action. Test: drives `Pmr171ChanUi_Tick()` through A/B, BAND held, the TX list close and RX; before the fix lines 264, 266 and 268 failed (saved.rx was the channel, tx_held DRAW, the radio stayed on the channel).
3. Scan return on the air: commit c77806a0. A scan retune that comes while keyed (`ts.ptt_req` or TX) is held in `sc_ret` and done by `tx_release()` at RX, before a held recall or restore. Test: PTT during the priority visit through `Pmr171ChanUi_Tick()`; before the fix lines 278 and 280 failed (the dial and mode moved to the old channel while keyed).
- The test's `chanui_key()` is a stub that does what chanui.c's does for A/B and BAND held (list_open, list_close, line 423); the glue functions are the real ones, extracted.
- Tests on c77806a0: test_chanrecall_glue ok. Firmware not built (the coordinator queues it). No radio.
- Next: the coordinator's build and merge check of chan-recall-2.

## Carry, 22 Dec 2026 (#98's new head b0097bd8 merged: 3cf7a9b1)
#98 now stands on #277 (which holds #260) and #214, with #98's mode rule kept over #315's (`docs/reports/chan-recall-mode.md`, Carry). The glue, its test and the Makefile take #98's side whole; then what #108 still adds was put back on #260's structure:
- The dial set again after the mode (`recall_body`, `scan_retune`): "CW Shift Keeps Signal" moves the dial when CW is set. W_HERE and W_RESTORE already set it after the mode.
- A band scan's own mode, side and DIGI codec (`sc_own`, saved by `scan_own_save()` at every scan start; `set_mode_dig()`): a band step after the priority channel comes back as RTTY or PSK with its side, not plain DIGI by its CAT mode. The priority channel (`mem` named) and a memory scan take the channel's mode. A band look's stop (W_HERE) still passes the band's CAT mode: its codec and side not covered.
Kept from #260/#277 instead of #108 (dropped here): holding ENTER, LEAVE and RECALL while keyed (`tx_held`, `keyed()`, `tx_release()`): #260's `want_put`/`apply_named` apply one request after key-up, UP/DOWN/knob included; the saved VFO's DIGI codec (`saved.digital`): #260's `vfo_own.digital` and `own_mode()`; a scan's retune while keyed (`sc_ret`): a PTT in a look stops the scan (`scan_ptt_returns`) and the stop is one request applied at RX; the DRAW and `save_vfo` fixes of round 2: `tx_held` and `save_vfo` are gone. #108's test cases for those went with them (`test_chanui_keyed` covers #260's).
Tests, host, on 3cf7a9b1: test_chanrecall_glue ok (#98's cases plus 4 checks: RTTY DI-L back after an FM priority channel, a CW channel and a CW band step with the CW shift on; they need `scan_own_save` and `set_mode_dig`, so on #98's glue they don't build, and no fail-before was run), test_chanui_keyed 0 failed (`set_mode_dig` stubbed there), test_modeset_glue ok (0 failed), test_chanui 0 failed.
Dry run (`batch-make.sh x`, BASE=3155ab50, batch 2, batch 3, 260 277 208 214 66 98 108): head fd52924e; left out: none.
Firmware build of 3cf7a9b1: queued in the coordinator's build queue (`fw chan-recall-2`), result not known at hand-back.

## Next
Aram's re-review of both heads; the queued build's result.
