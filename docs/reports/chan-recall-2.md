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

## Next

- The firmware build, owed: a merge check was running at hand-back (2026-12-17 08:40 UTC), so it wasn't started, per the brief.

## Round 2: Aram's review of #108 (17 Dec 2026)

1. Merge of #98 as approved (807dcb93): commit 59f3ee3c, conflicts in the glue and the Makefile, both resolved. `set_mode_dig()` now calls `set_mode_sides()` with the saved RTTY/PSK side; `set_mode()` takes two arguments as in #98; the Makefile's function list holds both sets of names (`mode_to_cat` left out: nothing in the test uses it, and -Werror refuses it unused). test_chanrecall_glue passed on the merge.
2. VFO lost after A/B in TX then BAND held: commit c77806a0. The key queue skips `save_vfo()` while a LEAVE waits for RX, and the TX list close no longer stores a DRAW over a waiting action. Test: drives `Pmr171ChanUi_Tick()` through A/B, BAND held, the TX list close and RX; before the fix lines 264, 266 and 268 failed (saved.rx was the channel, tx_held DRAW, the radio stayed on the channel).
3. Scan return on the air: commit c77806a0. A scan retune that comes while keyed (`ts.ptt_req` or TX) is held in `sc_ret` and done by `tx_release()` at RX, before a held recall or restore. Test: PTT during the priority visit through `Pmr171ChanUi_Tick()`; before the fix lines 278 and 280 failed (the dial and mode moved to the old channel while keyed).
- The test's `chanui_key()` is a stub that does what chanui.c's does for A/B and BAND held (list_open, list_close, line 423); the glue functions are the real ones, extracted.
- Tests on c77806a0: test_chanrecall_glue ok. Firmware not built (the coordinator queues it). No radio.
- Next: the coordinator's build and merge check of chan-recall-2.
