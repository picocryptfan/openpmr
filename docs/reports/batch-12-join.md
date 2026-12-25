# batch-12-join: AM's mend, FreeDV's tail and the Morse filter with power in watts (25 Dec 2026)

Branch `batch-12` from `origin/watts` (8db45c8d1). Firmware at 600c3f76c; tests and lists at d932b99b4. No radio, no key-up, no firmware build, no pull request.

The rounds before fix-4: whole in this file at cd60703bc.

## Batch-12-fix-4 (25 Dec; whole in this file at cd60703bc)
The three tests that failed were gaps in the tests. `PAST_9=1`: sectors 8-11 carry code and tables, and the layout check fails a build with under 65,536 B free in bank 1. `make-update.py` and `release-files.sh` take such an image. From test.15 the cable works; from test.14 test.15 goes on first; a USB stick keeps the settings from both. `batch-12a` 142f11b7c merged. 194 host programs, web 889 and panelsim passed on c45a434bd.

## Batch-12-join-2 to join-4 (25 Dec; branch `batch-12b`; whole in this file at d55f20938)
- **join-2**: `wspr-send` d13c69ea6 (af089a9c8, 9f7d6a5d3) and `world-channels` 25588de2f (6e2ed3f0a).
- **join-3**: `master` 193ab06b8, `tune-range-2` (12d5b4c4d) and #318 (1aefbce83). On the PMR-171 narrow FM on 10 m takes the IF path.
- **join-4**: the FT8, DSC, NAVTEX and fax decoders moved to sectors 8-11 (7bde018b8), the timer review (39d38baf7, 887f4eae6), `fdv-mend` 5ec0aab02 (583225ecb), the mic on 10 m (7c3b2f779). `test_pwr_b11` counts AM in watts on a filled table apart (fba2d27b3).

## Batch-12-join-5 (25 Dec; branch `batch-12c`; no radio, no key-up)
`batch-12b` holds a stray commit (f53c5130d, put back by 9a92f110c) and is not used again. The review of 4ac4da448: `review-batch-12b.md`, with the coordinator. That head built: 98,028 B free in bank 1 (the review's L6).
- **M1** (fcfa59723): a tune on the user's own power table runs at its step's drive, whatever power is set, on both ranges, and still under the watt protection.
- **M2** (fcfa59723): while the power is held under the tune's step no tune starts: "Tune: wait, PA cooling", before any relay moves, and an auto tune keeps its turn. On the link ERROR 9, detail 136.
- **L1** (fcfa59723, cd60703bc): a row of the watts table that isn't one gives no drive (`test_wattstab_bad`).

## Batch-12-join-6 (25 Dec; branch `batch-12c`; no radio, no key-up)
**The review's other Lows** (88afbe866, c480bfe00)
- **L2, in part.** The image ends with a word of its own (the linker script). A USB stick is written upwards after the whole erase, so a write that stopped leaves the word blank. It is read once, at the start. Without it there is no TX at all with that image: "TX off: firmware not complete", PTT_STATE 78. A spot written wrong before the end is not seen: that needs a CRC put into the file after the link, which is not built.
- **L3.** The long-sending note says "LONG TX: TAKE A BREAK SOON" where the BK4819 makes the FM (narrow FM from the mic on 6 m, VHF and UHF). Whether the hold lowers the power there is still not known; a power reading would settle it.
- **L4** is not mended here: `wspr-send-2` refuses a beacon that the hold would cut (`Pmr171TxProtect_DutyAhead`), so it comes with that merge.
- **L5.** The writer in sector 8 is looked at before an update or the rescue jumps into it: its stack, its first address, and an end that isn't blank. The rescue doesn't open without it, and the start goes on.

**`bias-offset` 38a0918e2** (merge a304b96b9, no conflict). Both percentages are 0. Its settings key is 64, as in the shared list. It broke one web test, "fix-344-5": the table's generator left out the bench image's row only when it wrote the file. Now it does so every time.

**Mends undone one at a time, in a copy.** Caught: 3 of M1's, 2 of M2's, 2 of L2's, L3's, L5's. Not caught: M1's `fl != 0u`. With the watt protection under the tune's need, `Pmr171Tuner_TuneFloor` is 0 already, so the guard is not reached there; no case that needs it was found. `test_pwrfloor_glue` has that case now.

**Tests**
- On the tree committed as 88afbe866, before `bias-offset` was merged: `test_pwr_b11`, `_t13` and `_t14` pass with their argument `build/pwr_forms.txt` (join-7 put this right: it stood under a304b96b9, by the logs' times). The failures of join-4's last run were its script's, which left the argument out.
- On a304b96b9: all 130 host programs whose rule or source reaches a file changed since cd60703bc pass, `test_pwrfloor_glue` 672,092 checks and `test_pwrcap_glue` 1,000,165 among them.
- On c480bfe00 (one name changed after the 130): `test_fault`, `test_rxlines`, `test_fwrescue` pass; `armsyn.sh` plain, dev and rx since 4ac4da448, 74 files each, 0 errors; `settings-rows-check.py` 0 failing.
- Web: only the files that read what changed, 183 of 184 at a load of 13; the one is "fix-344-5", and `settings-table.test.js` passes with its mend. **Not run:** all of web (it waits for a load under 6), panelsim, the layout check on an image with the end word.

## Batch-12-join-7 (25 Dec; branch `batch-12c`; no radio, no key-up)
**The reviews' last Lows** (reviews `review-tx-mends`, `review-12c-last`, with the coordinator)
- **M2a** (7d284fdd7): a hold that comes during a tune still ends it ("Power not lowest"), but no longer uses up the automatic tune. The sends under the hold ask and wait; the first after it tunes. The same end with no hold uses it up, as before.
- **M1a** (7d284fdd7): where the user's own table puts the tune's step over the Watt protection, the tune runs on the protection's figure by that table. In watts it ran on the power set. **In steps it ran at the step, over the protection by that table; that is mended too**, for the brief says a tune never goes over it. A sweep's or an outside tuner's carrier is not changed.
- **Low 1** (9b9d2e6ef): the image's last word is read guarded. Unreadable, it counts as missing: no TX, and the rescue still opens after three failed starts.
- **Low 5** (0478d3a2b): `usbctl.py` has words for check 78. The app had them (`web/oproto.js`).
- Functions changed in transmit code: `tx_factor` (`pmr171_eepromcal_glue.c`), `Pmr171Tuner_Tick` (`pmr171_tuner_glue.c`). At start-up: `Pmr171Fault_StartCount` (`pmr171_fault.c`).

**Known, not mended** (`review-12c-last`)
- Low 2: a file cut short on a USB stick, ending in an earlier sector, can leave the old image's last word behind it, so the cut isn't seen. A flash word that failed to write isn't seen either. Needs the CRC put in after the link.
- Low 3: an update writer cut 12 bytes before its end passes the look at it (one cut in 39,761). Padding the writer to 32 bytes would end that.
- Low 4: only once a bias percent isn't 0, or on the bias image: the watts tables were read at the stock's bias, so the figure shown and the hold under the Watt protection come out low. The trip on measured watts still acts. Read 17 m and 10 m again before a percent changes.

**Mends undone one at a time, in a copy.** Of ba6244ce9: `auto_band` left used up; reset without a hold; the protection's figure not used; the drive's ratio left out; a sweep's carrier raised too. Of 0478d3a2b: the last word read unguarded. 6 of 6 caught.

**Tests**
- On the tree committed as 7d284fdd7: `test_pwrfloor_glue` 755,933 checks, `test_tuner_glue` 12,703, 0 failed.
- Just before it (only a bound in `test_pwrfloor_glue.c` changed after): `test_pwrcap_glue` 1,000,165, `test_tuner` 428,500, `test_tuneoff` 1,222, `test_tune_glue`, `test_pwr_b11`, `_t13`, `_t14`, 0 failed.
- On the tree committed as 0478d3a2b: `test_fault` 22 of 22, `test_fwrescue` 766, `test_usbctl.py -k ptt_why` 2 of 2 (the rest of that file not run).
- On 0478d3a2b: `armsyn.sh` plain, dev and rx since d55f20938, 3 files each, 0 errors.
- d55f20938 built (the coordinator's queue, 10:38Z): text 1,171,168. **Not run on a later head:** the firmware build, the web tests, panelsim.

## Next
1. `origin/wspr-send-2`, at the head the coordinator names: ee2d0642d merges with 0478d3a2b with no conflict (tried with `git merge-tree`, not committed). First check that `git merge-base --is-ancestor f53c5130d <branch>` says no.
2. Every test program that merge touches, all web tests at a load under 8, panelsim once, `armsyn.sh`; then the queue: `fwrx batch-12b test_tuner_glue test_wspr_glue test_send_glue test_dec_glue test_txprotect`.
3. A review of `tx_factor`, `Pmr171Tuner_Tick` and `Pmr171Fault_StartCount` before an image with them keys.
4. When `release-15` is in `master`: merge it, and put the changelog's newer lines under the version after test.15; compare known issue 41 with test.15's pages.
5. On the radio, never done yet: code run from sectors 8-11, the mic on 10 m, the long-sending note.
