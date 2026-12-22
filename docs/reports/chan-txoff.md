# chan-txoff: a TX off setting per channel (21 Dec 2026)

Brief: `chan-txoff` (the owner's rule of 5 Dec 2026: no channel TX-locked by default; a per-channel TX off only as a setting the user picks in the channel programmer). TX lock, the TX range and every protection are unchanged.

## Where the flag lives
- Not in the extension: the record's own flags word, `chan_record_t.flags` (offset 0x48), bit `CHAN_FLAG_TX_OFF` 0x20000000 (`firmware/channel/channel_manager.h`), beside our skip bit 0x40000000. No new store id, no extension entry, no word of the channel store (the record is stored whole, so the capacity limit of 55 new extension entries is not touched).
- The extension (`chanui.h`: byte 2 power, 3 DCS, 4 DCS inversion, 5 step; inline only while byte 1 and bytes 6-15 are 0, `chanstore.h:15-18`) was not used: a bit there would make an inline ext non-inline and cost a word.
- An older image: it keeps the bit (its channel manager, CAT 0x40 write, the programmer and the link's raw tag all leave unknown flag bits as they are) and transmits as before. Every channel, old or new, reads TX on (bit 0); a channel stored over an empty record, or cleared, gets TX on.

## Commits
- c01ebc11: the flag, the programmer's "TX" row (on/off) and a " TXOFF" mark on the channel line (`firmware/chanui`), the key-up refusal, CHAN_GET/CHAN_SET carrying it (`firmware/memmap`), the page's channel table (`web/app.js`), tests.
- 2b6231a8: the key-up chain test's row for it.
- This report and `docs/protocol.md`: the docs commit after them.

## How the refusal works
- `chanui_set_on()` names the channel the radio is tuned to: the glue's `recall()` (entering channel mode, another channel, a channel scan's stop), each channel scan step; `restore_vfo()` and a band scan's step name none. `chanui_tx_off()` is true only while channel mode is on (state not VFO) and that channel is in use with its TX row off. It reads the record live, so a change in the programmer counts at once.
- `RadioManagement_SwitchTxRx` refuses with the new `TXR_CHAN_TX_OFF` ("TX off: set off for channel", shown on screen as the other refusals; PTT_STATE third byte 63), right after CW practice. Every key-up goes through it: PTT, CAT PTT, the link's PTT (`RadioManagement_Request_TxOn`) and TUNE.
- Not a new `txp_result_t`: the next one would be 17, which PTT_STATE keeps as "none named" (`docs/protocol.md`), and `test_txrefuse` holds the policy's numbers equal to their wire codes. So it is in the refusal list (`firmware/txrefuse`), not `Pmr171TxPolicy_Check`. Because of that, the tuner's own precheck (`pmr171_tuner_glue.c` `check()`) and DMR's `Pmr171TxPolicy_DmrPtt` don't see it; the key-up itself is refused in SwitchTxRx. Whether a DMR key-up passes through SwitchTxRx was not checked: not known.
- Answered by review-251 (F3): a CAT or link frequency set in channel mode left `on` set; fixed below.

## Link and page
- The protocol already had it: CHAN tag 0x0C flags bit 1 TX off (`OPROTO_CF_TX_OFF`, accepted by `oproto.c`). The firmware dropped it; now `memmap_to_chan` sends it and `memmap_from_chan` stores it, and the bit is named (left out of the raw tag). No protocol change.
- `web/app.js`: the channel table gets a "TX off" checkbox column (the CSV columns and the bulk set already had it).

## Tests (host, on 2b6231a8)
- test_chanui 0 failed (new `t_txoff`: default and old records TX on, the row shown and stored, refused on that channel, lifted on another channel and on the VFO, kept across a reload, a new channel TX on); test_memmap ok (CHAN_GET/SET bit 1 both ways, not in raw); test_txrefuse ok (63, its text); test_txchain 16 alone, 117 pairs, 0 failed (new row: refused after practice, PTT ask kept); test_txrefuse_glue 47 checks 0 failed; test_acall_glue 163 checks 0 failed; test_pttwait 0 failed; web channels, chan-steps and pages tests (node): node exit 0, pass 19, fail 0.
- Before the change the new tests don't build (CUI_I_TX, chanui_set_on, CHAN_FLAG_TX_OFF, TXR_CHAN_TX_OFF missing): a failure, though not an assertion failure.
- Not run: panelsim (a merge check was running), the firmware build: not built, no size line. The full host suite is the merge-check queue's.

## Radio rows (receive only, no key-up)
1. Channel mode, a stored channel, MENU, turn to "TX": shows "on". Set it "off": the channel line shows " TXOFF".
2. With the owner there (a fault here would key): press PTT once briefly on that channel: "TX off: set off for channel" shows and nothing keys (the refusal comes before any TX switching).
3. Turn to another channel, then A/B to the VFO: no TXOFF mark. Rows needing a key-up to show "lifted" wait for the owner.
4. Reboot: the channel still shows TX off. Set it "on" again.
5. From the page: read channels, the TX off box is ticked for that channel; untick, write, read back.

## Docs made out of date
- `docs/manual` has no page for the channel menu (only "BAND held: channel mode"), so the TX row is not in it; a page for the channel menu is a docs job (it needs STYLE.md).
- "How the refusal works" above: `chanui_tx_off` also counts a scan's channel in the VFO state, and the tuner's pre-check now sees TX off (below).

## Review-251 fixes (chan-txoff-2, 55ec4102)
- F1, traced: `Pmr171Keys_EncoderCount` runs every main-loop pass, TX included, and in channel mode hands the knob's and the link's KEY turns to `Pmr171ChanUi_Turn` with no TX check; the tick's `chanui_turn` then `recall()`s, naming the channel and setting `df.tune_new`. Fixed in `RadioManagement_ChangeFrequency`'s keyed move: after the policy and switch checks, `Pmr171ChanUi_TxOff()` unkeys (CAT's PTT dropped too), and the step stands, so RX comes back on the channel shown. New `test_txmove` (the keyed move cut by `tools/txmove_cut.awk`): 4 failed on a53edc32's radio_management.c, 0 on 55ec4102.
- F2: `scan_set_priority_mem` gives the scan the priority channel's number; `out.mem` reports it during the look and after a stop that stays there (a memory scan's `idx` becomes it). The glue names it with `chanui_scan_on`, which `chanui_tx_off` counts in the VFO state too (a band scan) until the next `chanui_set_on`. Tests: test_scan `t_prio_mem` (the look, then PTT in HOLD), test_chanui rows; on a53edc32 they don't build (new functions).
- F3: the radio has no frequency entry in channel mode (its keys are channel mode's: `uk_route` UK_S_CHAN, MODE and BW beside), and `docs/stock-firmware.md` doesn't say what the stock does with a CAT set there. So a set from outside channel mode's steps names no channel (`Pmr171ChanUi_FreqMoved`), channel mode left as it is: CAT (`glue_set_freq`, Hamlib's path), the link's STATE_SET, and the VFO's dial and typed frequency (for a band scan's priority stop). A scan keeps its own. Glue only (no glue host test); test_chanui pins that `on` none refuses nothing.
- Bit 29: the stock backup's sector 14 (block + 0x24, 0x74 stride, flags at record + 0x24), read only: 36 records with a frequency, 0 with bit 29, 0 with bit 30, 33 with bit 7. Kept.
- F5: the tuner's `check()` returns `TXP_REFUSED_TX_LOCK` while the channel's TX row is off, so the tuner refuses before its relays. The text it shows for that is not checked on a radio.
- F7: a save from the VFO into a channel gives TX on whether the slot was empty or not (the brief's "fresh save", read as any save from the VFO); the skip bit is kept as before; the programmer's TX row keeps the user's choice. test_chanui row (it fails on a53edc32's chanui.c by reading: `if (!was)` kept the bit; not run).
- Review (d): a record with bits 31, 30, 28 and 7 set and 29 clear reads TX on; with 29 as well, TX off.
- F6 (DMR): unchanged, no DMR key-up exists; when it is wired, `Pmr171TxPolicy_DmrPtt` must ask `Pmr171ChanUi_TxOff`.
- Left for the next review (done in round 3 below; this line had two errors, review-251b R9: `band_to` did reach `FreqMoved` through `tune_to`, and the knob did not lift the refusal).

## Review-251b fixes (chan-txoff-3, 053f1590)
The rule (the coordinator's, from F3): a channel's TX off holds while the radio is on that channel; a set that moves the radio off the channel's frequency ties it to no channel and lifts it; a set that leaves the frequency as it was lifts nothing. Moving back does not tie it to the channel again (R11: leaving channel mode instead is the owner's call).
- R1 fixed: one helper, `Pmr171ChanUi_FreqMoved(from_hz, to_hz)` over `chanui_freq_moved` (chanui.c), clears only when the two differ and no scan runs. The link's STATE_SET passes the frequency it is on and the one asked; `tune_to` and `band_to` pass theirs (band_to before the band memory moves the dial). Tests: test_chanui R1 row (a set of the same frequency keeps TX off on channel 3), test_setstate_glue (a STATE_SET of the frequency it's on passes from == to). Both use the new two-argument call, so they don't build on 113b39b0; the bug itself was the old call with no arguments (read, review-251b).
- R2 fixed: the same helper, the frequency before and after, at each setter: the knob (ui_driver.c, after its rounding), the link's turn, UHSDR's band keys (`UiDriver_ChangeBand`) and the touch keyboard's band and frequency keys (ui_vkeybrd.c), FT-817 CAT (cat_driver.c: the frequency set and the memory write), the stock CAT set and the CAT band select (cat_glue.c), the mode key's dial (`Pmr171ModeKey_Set`), the FT8 app's open and back (uiapps_glue.c), the satellite app's RX set, and the SWR sweep's steps and restore. None is in a path a recall takes. The SWR sweep and the satellite app follow the same rule: a start that moves the frequency lifts the channel's TX off; one that starts on the channel's own frequency stays refused. Host tests reach only the decision (test_chanui rows, R2 (b): the priority look's channel in the VFO, a knob step lifts it); the setters are glue with no host test, checked by the firmware build (not run by this job).
- R4 fixed: the chan_off unkey calls `Pmr171TxRefuse_Note(TXR_CHAN_TX_OFF)`, as the key-up refusal does (radio_management.c): 63 to the links through the refusal tick, the same text on screen. test_txmove row; on 113b39b0 it fails by reading (no Note there; not run).
- R3 answered: the unkey joins the refusal branch the policy and switch refusals use; no change. `ptt_break_timer` not reset, as for the older refusals. What SwitchTxRx's RX branch does for the TX timer, SWR trip and tuner: not re-read, not known.
- R5 not changed: the tuner's pre-check returns a `txp_result_t`, and that type has no channel reason; adding one changes the TX policy's results, which by reading radio_management.c:1004 are sent to the links as they are. The refusal is right; only its label differs. The coordinator's call.
- R6 / F7 kept as it is: any save from the VFO gives TX on, the owner's rule that no channel is TX-locked by default; the skip bit is kept. The owner should know.
- R7, R8 not changed: R7 predates this work and holds for TX-on channels too; whether set_mode and SetPowerLevel act while keyed is not known. R8 (split after the unkey): not traced, TX stays refused.
- R10: noted; no new test for key and signal stops on the priority channel.
- Not known: a build with PMR171_BOARD and without PMR171_CAT would see the knob's `chan_from` unused (the call is under both); whether such a build exists was not checked. The firmware was not built by this job.

### Tests (host, on 053f1590)
test_chanui 0 failed, test_memmap ok, test_txrefuse ok, test_txchain 0 failed (117 pairs), test_txrefuse_glue 0 failed (47), test_scan ok, test_txmove ok, test_tuner 0 failed (1312), test_setstate_glue ok, test_modeset_glue ok, test_modekey_glue ok. No firmware build, no radio.

- Tests (host, 55ec4102): test_chanui 0 failed, test_memmap ok, test_txrefuse ok, test_txchain 16 alone 117 pairs 0 failed, test_txrefuse_glue 47 checks 0 failed, test_scan ok, test_txmove ok, test_tuner 1312 checks 0 failed. Not run: the firmware build, panelsim.

## R11 and R5 (chan-txoff-4, 1155f26f)
- R11 (the owner, 21 Dec 2026, "Yes"): a real move (`chanui_freq_moved`, from every `Pmr171ChanUi_FreqMoved` caller: CAT and Hamlib frequency and band sets, the link's STATE_SET, the keypad and band memory, the mode key's dial, the band key, the knob and the link's encoder, the virtual keyboard, the apps, the SWR sweep and its return, the satellite app) now leaves channel mode, its menu, pick, name entry or a list opened from it, for the VFO state; the glue's poll closes the list. Never during a scan (chanui) or a recall (`in_recall`, glue). A list opened from the VFO stays; a set to the same frequency stays.
- Default chosen: the new frequency and the mode, tones, power and split the moving path left stay; `restore_vfo` is not called (it puts back the frequency saved on entry, and would undo a mode key's, band key's, app's or satellite split's own settings). The brief named `restore_vfo`; the code's restores the old frequency, so the leave is A/B's state change without it.
- R11 test: test_chanui, 8 new checks (no move, scan, channel, its menu, a rename, the list from it, the list from the VFO, the VFO). On the old code it does not build (`chanui_freq_moved` returned nothing). No glue test reaches it: test_setstate_glue and test_modeset_glue stub `Pmr171ChanUi_FreqMoved`; the poll's list close is checked only on the radio (not run).
- R5: `check()` records `chan_off`; `start_tune` (TUNE and the auto trigger) says `txr_text(TXR_CHAN_TX_OFF)` and notes it (63 to the links). TX lock keeps "TX not allowed here". Test: test_tune_glue, 2 new checks (the Makefile links txrefuse.c); against the old glue it does not build (the note stub has no caller).
- Left for the next review: the key-up recheck (tuner.c:644) and `tun_start` after the relays idle still say "TX not allowed here" if a channel turns TX off mid-tune; whether the screen shows the R5 text twice (the tuner's line and the note) is not known.
- Tests (host, tree of 1155f26f, run just before the commit; test_tune_glue again on it): test_chanui, test_memmap, test_txrefuse, test_txchain, test_txrefuse_glue, test_scan, test_txmove, test_tuner (1312 checks), test_setstate_glue, test_modeset_glue, test_modekey_glue, test_tune_glue: 0 failed. No firmware build.

Next: the coordinator's firmware build of 1155f26f and merge check; a radio row: a CAT frequency set on a channel shows the VFO.
