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
- A DIGI channel comes up DI-U: the channel record has no DIGI side field (stock CAT modes), and USB is
  the project's default. Saving DI-L to a channel still stores plain DIGI; a side field would need a
  record format change (not done).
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
Yes: test.11 has the same fault. The fork's tag `v1.0-beta1-test.11` (eaf48bce4, in the old fork repository)
has `recall()` calling `set_cat_mode()` before `df.tune_new`, and `set_mode()` asking
`RadioManagement_IsApplicableDemodMode()`. For the known-bugs list.

## Firmware build
`tools/build-uhsdr.sh firmware-pmr171`:
- e2f2b81d (read from the job's log by the coordinator): firmware-pmr171 rc=0 161s warnings=36
  errors=0; layout: bank 1 807140 B used, 110364 B free.
- 201495d6 (fix-98-1): firmware-pmr171 rc=0 246s warnings=36 errors=0; layout: bank 1 807308 B
  used, 110196 B free (168 B more used than e2f2b81d); bool order check 0 failing.

## Not changed (Aram's follow-ups, on master too)
- UP, DOWN and the knob reach `recall()` in channel mode with no TX check in this file.
- `save_vfo()` doesn't keep `digital_mode`: an RTTY VFO can come back as plain DIGI.
- `RadioManagement_SetDemodMode()` can move the dial by the sidetone ("CW Shift Keeps Signal").
- AM: `set_mode()` sets AM whatever the translation setting; Settings doesn't offer it off in AM.
- The CW-L check expects `cw_lsb` set; #72 and #97 make CW-L plain CW, so it follows them at merge.

## Next
Aram's re-review of 201495d6; the follow-ups above are for separate jobs.
