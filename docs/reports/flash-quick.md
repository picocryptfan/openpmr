# flash-quick: flash room without a behaviour change

Brief `flash-quick` (22 Dec 2026). Branch `flash-quick` from `origin/batch-1` (9ed1161f). Commits: b04cff64 (13 more files at -Os), a96f0aef (`pmr171_fm_glue.c` back to -O2), then fix-296 (review-296's findings): six more files back to -O2, then fix-296-2: `js8_msg.c` and `t9.c` back to -O2 (they grew at -Os), so 5 files stay at -Os.

## Result: not known for the head; 11 KB on b04cff64, less now
| Region | Before | After (b04cff64) | Back |
|---|---|---|---|
| Bank 1 used / free | 833,348 / 84,156 B | 822,096 / 95,408 B | 11,252 B |
| Sectors 8-9 used / free | 260,899 / 1,245 B | 260,791 / 1,353 B | 108 B |
- Before: the build of check-287 (c41c1df2), whose image sources match 9ed1161f. After: `tools/build-uhsdr.sh firmware-pmr171` on b04cff64: rc=0, flash guard 59 of 59, layout, legacy, eeprom, nor, pins and SAI checks ok.
- Neither a96f0aef nor the fix-296 head has been built by this job. The head's firmware build is queued (`fw flash-quick ...` in the coordinator's build queue); its layout lines are not known yet. The coordinator's chain build `fc-b4q` (41085052: #296's a96f0aef first, then batches 2-4) passed layout with 72,660 B free in bank 1.
- fix-296-2 (6e272388) is not built yet either: `fw flash-quick` (the head) and `fw fc-b4r` (chain 6fb4a25b: origin/master 31aa94b3 plus 73 pull requests in the coordinator's order, #296 first, none left out for conflicts) are in the coordinator's build queue, seventh and eighth at 16:42 UTC; their bank 1 and sectors 8-9 figures are not known yet.
- In the b04cff64 build, the six files fix-296 puts back at -O2 gave 5,138 B of the code saving and `fm_glue` 1,032 B (per file, own functions only). What the 5 left give with LTO's cross-file inlining is not known until the head is built.

## What changed
- `uhsdr/mchf-eclipse/Makefile`: #64's -Os lists gain `memmap`, `mainview`, `pmr171_js8_ui`, `pmr171_wspr_ui`, `pmr171_modekey_glue`.
- How they were picked: none has a function reached from an interrupt handler by direct calls (the layout check's walk over the whole ELF), none is TX switching, TX protection, DSP or audio.
- Kept at -O2 (fix-296, review-296 item 2): what runs on every keyed main-loop pass before `Pmr171TxProtect_Tick` (`ui_driver.c:8362`), so the SWR, PA temperature and TOT trips wait no longer than before:
  - satellite tracking: `pmr171_sat_glue.c`, `sat.c`, `sat_look.c` (`Pmr171Sat_Tick`, `ui_driver.c:8351`; SGP4 every 250 ms and the pass search at `pmr171_sat_glue.c:223-231`);
  - the BT module: `btmod.c` (`Pmr171Bt_Poll`, `pmr171_cat_glue.c:1054`, calls `bt_rx` and `bt_poll` each pass, `pmr171_bt_glue.c:210-212`);
  - the channel store: `pmr171_chan_glue.c`, `chanstore.c` (`Pmr171Chan_Poll`, `pmr171_cat_glue.c:1053`, calls `chanstore_erase_stuck` each pass, `pmr171_chan_glue.c:209-210`).
- Reached before the protection tick only when a link command arrives while keyed, left at -Os: `memmap.c` (from `pmr171_oproto_glue.c`, `Pmr171Oproto_Poll` at `pmr171_cat_glue.c:1129`) and `pmr171_modekey_glue.c` (`Pmr171ModeKey_DigiStart` from `pmr171_cat_glue.c:240`). Their callers, `cat_glue` and `oproto_glue`, are already -Os on master (#64), as is `cat_dispatch`: so CAT and link handling already runs at -Os before the protection tick. Whether that matters is the next review's call.
- Back at -O2 (fix-296-2): `js8_msg.c` (5,144 to 6,554 B at -Os in b04cff64) and `t9.c` (1,544 to 2,382 B), which grew at -Os.

## Hand check: interrupts (review-296 items 3, 4)
- `txc_refused` (`firmware/txcarrier/txcarrier.c:198`) is called from `txc_fm_hi_unknown` (`:182`), `txc_key` (`:246`), `txc_retune` (`:364`) and `Pmr171TxCarrier_Refused` (`pmr171_txcarrier_glue.c:164`). Their callers: `Pmr171TxCarrier_FmHiRefused` (`:146`), `Pmr171TxCarrier_Key` (`:251`, from `RadioManagement_SwitchTxRx`, `radio_management.c:1772`), `Pmr171TxCarrier_Move` (`:343`), `Pmr171TxCarrier_MoveRefused` (`:364`), `Pmr171TxSwitch_KeyUpRefused` (`pmr171_txswitch_glue.c:106`). On the PMR-171, PTT runs from the main loop only (`ui_driver.c:8312`). None of these is address-taken (a search for them in initializers and assignments found none).
- `flash_ops` (`pmr171_chan_glue.c:68`) is passed only to `chanstore_open` (`:110`) and used only through `s->fl` in `chanstore.c` (e.g. `:72`); every `chanstore_*` function is called only from `pmr171_chan_glue.c`. `backend` (`:250`) leaves only through `Pmr171Chan_Backend` (`:254`) to `chan_init` (`pmr171_cat_glue.c:880`, `Pmr171Cat_Init`, from `CatDriver_HandleProtocol`); `channel_manager.c`'s `chan_*` are called from `cat_glue`, `chanui_glue`, `oproto_glue` and the CAT ops table (`pmr171_cat_glue.c:815`), driven by `cat_rx` in `CatDriver_HandleProtocol`.
- On the b04cff64-era ELF in this worktree (built 02:46 UTC), a direct-call walk from all 30 interrupt handlers (207 functions reached) reaches none of `txc_*`, `si5351_tx_plan`, `Pmr171TxCarrier_*`, `RadioManagement_SwitchTxRx`, `RadioManagement_HandlePttOnOff`, `chan_*`, `chanstore_*`, `Pmr171Chan_*`, `c_load*`, `c_store*`, `g_map`, `g_prog`, `g_erase` or `flush`. Script: `~/.cache/tmp/fix-296/isrreach.py`.
- Not followed: 16 reached functions make indirect calls (USB OTG, DMA, PendSV, SPI2, the soft I2C bus, the voice keyer's `start` and `stop`, `put_byte`). None of the channel or carrier functions above is stored in a table they could call, as far as the search shows; their tables' targets were not each traced. Answer: none of `txc_refused`'s callers or the two tables' functions is reached from an interrupt, by direct calls or by the address-taking found.
- Why `txc_refused` changed (364 to 408 B in b04cff64) is still not known; its callees are in `txcarrier`, `si5351` and `bk4819`, none on the list. To check on the head's build.

## Open
- review-296 item 9 (the Safety box): the PR body now says why it is ticked.

## Tests
- Host tests, at -Os and -O2, on b04cff64's sources: `test_sat`, `test_chanstore`, `test_memmap`, `test_t9`, `test_btmod`, `test_mainview`, `test_js8_words`, `test_js8` (16 of 16 runs pass); at -Os `test_chan_glue`, `test_modekey_glue`, `test_modeset_glue` pass. fix-296 and fix-296-2 change only the Makefile; no host test was run for them. No full host suite (the merge-check queue runs it).

## Radio run before merging (on the build of the merge result)
The coordinator alone, receive only:
1. Every mode on the mode key, each with its default sideband.
2. The FM app opened and closed.
3. The BT screen (pairing), T9 entry, the MEM map, the JS8 and WSPR screens.
4. The satellite tracking screen with a GPS fix.
5. Channel save and recall, and an update over the link.
With the owner at the radio:
6. A refused key-up (TX lock, or outside the TX range), with the right reason shown.
7. TX power on a second band.
8. One FT8 key-up.
9. A settings save and a power cycle.

## Next
1. When the queued build has run: its layout lines (bank 1 free, sectors 8-9) from `~/.cache/tmp/coord-dry/build-flash-quick.log`, into this report and the PR body; then the per-file and `txc_refused` comparison (`~/.local/state/openpmr/flash-quick/files.py` and `compare.py`).
