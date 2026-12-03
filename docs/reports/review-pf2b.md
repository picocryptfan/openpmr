# review-pf2b: the store's read table, the erase cap, the autosave skip, the protocol poll

Job review-pf2b, 3 Dec 2026. Main `parity-fix-2`, fork `parity-fix-2`. No device. Code read, no host run of my own but the checks below.

| Item | Verdict | How known | Fix |
|---|---|---|---|
| 1 Flash safety | sound | Code: every settings erase is `pmr171_erase_page` → `Flash_Erase` (guard: sectors 10-13 only, refused with banks swapped); `Pmr171Flash_ChanErase` takes 12 or 13 only; the cap returns before `fl->erase` after 3 failures, reset by a good erase; a transfer and the power-off save use the same paths. The diffs write nothing new and nothing near the serial EEPROM; the removed background erase is gone whole. High. | none |
| 2 Read table | sound | Code: `Flash_Program` marks it stale on entry (slots, key records, marks); every page erase drops it (`tab_page` 0xFF), as `Flash_Format` and `Flash_InitA` do; page switch and shrink rescan whole. Two valid pages: InitA formats (erase drops it). Mid-transfer: InitA finishes it (from-page erase drops it). Torn slot: the same check as `pmr171_find`. Ids past 1023: none written (NB_OF_VAR 1023, settings 668); past the table falls back to `pmr171_find`; key words (0x4B59) are skipped by both. Readers: only `config_storage.c`, from the main loop; no interrupt; the build calls no service hook, so none sees it half built. One difference: a slot that reads differently later keeps its first read (the old scan re-read each look-up, so it could differ inside one save). Host case `case_table_vs_scan` (pf2-fix-2). High, not run on the radio. | none |
| 3 Autosave skip | risk | Code: the power-off save (`UiDriver_PowerDownCleanup(true)`) runs `UiConfiguration_SaveEepromValues` to its end, a transfer included, before the regulator drops; no time cap. Not run: power-off without saving, a pulled or flat battery. Then lost: every value changed since the last completed save. `pmr171_autosave[2]`: at most +1 per 60 s (no back-off), uint32, no wrap in practice; but with autosave skipping, only power-off and menu saves fill the page, so the skip lasts as long as those take to write ~668 slots (weeks of use, not the last 16 %). Whether the power latch holds through a 2-4 s erase on battery: not checked (hardware). | none (pf2-fix Next: skip only when free < changed + margin) |
| 4 Poll 3 times a pass | bug, fixed | Code: `pass_begin` ran each call, so the per-pass caps were per call: `MW_PASS_FRAMES` 8 frames a port, menu SET steps 250, and in TX `MW_PASS_STEPS_TX` 16 (menuwalk.h: "the SWR trip and timers tick between") became 48 between protection ticks. Time-based and sound: noise push (1 s), USB idle (5 s), Bluetooth idle (closes once), `opctl_poll` (keep-alive, TX wait, prompt), streams `due()`, panel (250 ms), link keys' end, menu push, Koch and CW text (state). Risk, low: decoder text 4 batches a call (12 a pass), bounded by the CDC's room. | fork 11773473 + 0846f398: `Pmr171Oproto_PassStart` from `CatDriver_HandleProtocol`, `pass_begin` once a pass. 11773473 alone holds every port after 8 frames: merge both. No `test_oproto` case reaches it (the glue isn't in it; `test_send_glue` takes only the JS8 send case). |

## Runner (last job's, pid 1995616)
`sum.txt`: "test rc=0" (`make -s -C firmware check test` on main fc822913, fork 045ad7a3). It ended in the first build with no output (no "build" line, empty log): builds not run there.

## Checks (fork 0846f398, main d44ba635)
RESULTS

## SWD reads (no halt, no write)
1: `pmr171_chan_erase_stuck` 0; FLASH_CR2 0x5200210C SER clear between saves. 2: read the valid page (0x08140000 or 0x08160000, 128 KB) and `pmr171_tab_val`/`pmr171_tab_has`, `pmr171_tab_next`; off-line, the last good copy of each id up to `tab_next` must equal the table. 3: `pmr171_autosave` [0] up 10 s after a change; with fewer than 668 free slots (from the page read) [2] up once a minute. 4: none direct (statics); from a client, a 20-frame burst answered over several passes, not dropped.

## Next
NEXT
