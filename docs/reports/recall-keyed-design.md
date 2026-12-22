# recall-keyed design: one place decides the settings a key-up uses

For the next #260 job. Read at `recall-keyed` d1f110c8 (base #251, 21 Dec 2026); nothing built or run. Paths: glue = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_chanui_glue.c`, chanui = `firmware/chanui/chanui.c`, uid = `drivers/ui/ui_driver.c`, rm = `drivers/ui/radio_management.c`; other `*_glue.c` files are in `drivers/pmr171/`. The rule is review-260e's: the settings on the air follow from which channel is named, or none, applied in one place at RX, with key-ups held until it has run.

## 1. The state
Today "named channel or VFO" is spread over six things, each written in several places:
- `cui.on` (chanui.h:90), set through `chanui_set_on` (chanui:700) by recall (glue:130), restore_vfo (glue:182), scan_vfo (glue:197), scan_retune (glue:411) and `chanui_freq_moved` (chanui:705); `cui.on_scan` (chanui.h:91, chanui:701) makes a scan's `on` count in VFO mode.
- `cui.state` (CUI_VFO, CUI_CHAN): `chanui_tx_off` (chanui:716-720) reads state, `on` and `on_scan` together to decide the TX-off row.
- `cui.scanning`, the only thing `Pmr171ChanUi_KeyUpWait` reads (glue:292).
- Five holds in the glue: `tx_held` (glue:39), `sc_held` (glue:45), `cat_mode_req` (glue:259), `moved_left` (glue:299), `in_recall` (glue:124).
- `saved` (glue:41), the VFO's own, filled by `save_vfo` (glue:164) from three places with three guards (glue:247, 496, 504).

Replace them with one value and one request. `cui.on` becomes "applied": the channel whose settings the radio has now, or CHANUI_ON_NONE, written only by the apply step (section 3). Beside it a request slot `cui.want` {ch, how, hz, mode, set}, where `how` is FULL (recall `ch`), RESTORE (none: the VFO's own frequency, mode, filter and split) or HERE (none: keep the frequency and mode in effect, or the scan's `hz` and `mode` when given). Every transition writes `want` (last writer wins) and nothing else writes `on`. `on_scan` goes: the TX-off row follows `on` alone. `cui.state` stays the screen (channel mode, list, menus) and no longer decides settings.

## 2. Transitions (14)
| # | Transition | Today | Writes |
|---|---|---|---|
| 1 | Step: UP/DOWN, knob (chanui:310-318, 527) | act RECALL glue:243; past the last used LEAVE (chanui:313) | FULL cur; RESTORE |
| 2 | Enter channel mode: list MENU on a used line (chanui:442-445), CAT 0x42 1 (glue:490-497, chanui:376-396) | ENTER glue:241, save_vfo glue:496 | FULL cur |
| 3 | Leave: A/B (chanui:427), list's A/B (chanui:365-371), 0x42 0 (chanui:380-385) | restore_vfo glue:242 | RESTORE |
| 4 | List close (chanui:351-363), in TX held by `tx_held` (glue:463-467, 481) | recall or restore at RX | FULL cur; RESTORE |
| 5 | Menu edit (chanui:398-401), Clear (chanui:503-514) | RECALL after each edit; Clear steps on or LEAVE | FULL; RESTORE |
| 6 | A frequency move: 18 callers of `Pmr171ChanUi_FreqMoved` (glue:300-310): knob uid:3942, dial uid:3789, band key uid:3757, keypad and band select uikeys_glue:195, 270, CAT cat_glue:256, 772 and `drivers/cat/cat_driver.c`:800, 1072, link oproto_glue:408, mode key's dial modekey_glue:235, apps uiapps_glue:2650, 2684, satellite sat_glue:249, SWR sweep swrsweep_glue:95, 108, `ui_vkeybrd.c`:399, 677 | #251's rule (chanui:702-714): `on` cleared, channel mode left, split, tones and power left as they were (review-260e 1) | HERE if `on` names a channel, else nothing |
| 7 | Mode or filter key without a dial move (channel mode keeps MODE and BW: `firmware/uikeys/uikeys.c`:201-204), CAT mode, tone or power sets | not a transition | not a transition: the change stands until the next one |
| 8 | Scan start (glue:245-248) | save_vfo only from CUI_VFO and `!on_scan` (review-260e 2) | nothing; snapshot (section 4) if `on` is none |
| 9 | Scan step and priority look (scan_retune glue:409-414) | names the tuned channel (`on_scan`) | frequency and mode only; `on` unchanged, key-ups held |
| 10 | Scan stop (scan_tick glue:428-447) | at RX recall (glue:444) or scan_vfo (glue:445); in TX only the retune is kept (glue:438) and applied at RX (glue:473) without the channel's tones, split and power | FULL m, or HERE {o.hz, o.mode}, in RX or TX alike |
| 11 | Priority return (a look's retune, glue:439) | names none | HERE {o.hz, o.mode} |
| 12 | Channel write or delete over USB: `memmap_set` (oproto_glue:1005), `memmap_chan_set` (oproto_glue:1036), region sets `chansets_load` (chansets_glue:16, 23) | nothing: the TX-off row reads live, the rest stays the old record's; a delete leaves `on` naming an empty channel | new hook: if it touched `on`, FULL on (in use) or as the menu's Clear (channel mode) / HERE (VFO mode) |
| 13 | BAND held in VFO mode (glue:504) | save_vfo: after a VFO-mode stop the channel's settings become the VFO's (review-260e 3) | nothing; `read_vfo` into `cui.vfo` for the list's save only |
| 14 | Power-on (chanui_init, chanui:285-292) | names none in VFO mode, but the power-off saves (uid:5424/5454, uid:5415 before a restart) stored a channel's power, tones and split (`ui_configuration.c`:176, 303-304, 281) as the VFO's, its TX row unchecked | before either save, if `on` names a channel, or a scan from the VFO runs or its stop waits (`own_kept`, review-260g 1: a band scan's too), apply RESTORE at once; the autosave stores the VFO's own in a channel's or a scan's place (`Pmr171ChanUi_SaveOwn`, review-260g 2) |

## 3. The apply step
`apply_named()` in the glue, called once at the end of `Pmr171ChanUi_Tick` (before the draw, glue:515) when `want.set` and `ts.txrx_mode != TRX_MODE_TX`; an asked key-up does not stop it, since the switch is held. It takes `want` and clears `set` only if no writer wrote it meanwhile (a sequence count: which context FreqMoved and the USB handlers run in is not checked here).
- FULL on a channel in use: if `on` is none, snapshot first (section 4). Then mode (`set_cat_mode`), filter (`chanui_filter`), frequency (`Pmr171BandPull_Recall`), split and TX VFO (`set_split` rx, tx), tones, and the power step or level stored, or the VFO's own power when stored as 0. `on` = ch.
- None, or FULL on an empty channel: if `on` named one, tones and power from the VFO's own; split from the VFO's own on RESTORE, off on HERE. RESTORE also sets frequency, mode and filter from the VFO's own; HERE sets `hz` and `mode` when given. `on` = none.
- Then `UiDriver_UpdateDisplayAfterParamChange`, the list closed if channel mode was left (today `moved_left`), the draw marked.
- The TX-off row needs nothing more: `chanui_tx_off` reads `on`, set only here, and the record's flag live.
Key-ups: `Pmr171ChanUi_KeyUpWait` returns `cui_ready && (cui.scanning || cui.want.set)`, read where it is now (rm:2302), with the mic's let-go rule unchanged. Writers set `want.set` before they return, so a key-up asked after any transition waits for the next Tick's apply. The power level is set again for the TX band at the switch (rm:1769), as now.

## 4. The VFO's own settings
`vfo_own`, today's `saved` fields (glue:41): RX frequency, the other VFO's dial, split, mode, CW side, filter, both tones, power level. While `on` is none the radio's settings are the VFO's own, so VFO-mode changes stand. A snapshot is taken in two places only, both with `on` none: in the apply before a FULL, and at a scan start (the scan moves the frequency before any stop). Nothing writes `vfo_own` while `on` names a channel, which closes review-260e 2 and 3. The list's save keeps `read_vfo` and `chanui_set_vfo` (glue:149-162, `cui.vfo`): the radio as it is now, a different thing.

## 5. What #260 can delete, and the tests
Deleted: `tx_held`'s deferral (glue:39, 464, 481; the list still closes in TX so the TX screen draws), `sc_held` (glue:45, 306, 438, 473), the keyed hold and the drop of `cat_mode_req` (glue:307, 490: 0x42 becomes a `want` write at the Tick), `moved_left` (glue:299, 309, 482-486), the three guarded `save_vfo` calls (glue:247, 496, 504), `restore_vfo` and `scan_vfo` (glue:180-203) and recall's own `chanui_set_on` (glue:130), merged into the apply; scan_tick's stop branches (glue:428-447) become one `want` write; `on_scan` and `chanui_scan_on` (chanui.h:91, chanui:701, 717). Kept: `in_recall` (as the apply's guard), the scan hold, keys and knob dropped keyed (glue:474-480).
Tests, in `firmware/test/test_chanui_keyed.c` with its harness (the request block cut from rm, `CKG_REQ`, Makefile:1277; the real Tick; the switch's record `keyed_on`, line 468, given any column it lacks):
- Fixture, made-up values: VFO 145.500 MHz FM, no tone, split off, step 3; channel 5: 146.520 RX, 147.120 TX, a tone, power 0 ("as VFO"), TX row off; channel 9: 146.940, another tone, power 2, TX row on.
- One row per transition above, each in three timings: done at RX then key-up; done with the key-up asked (held one Tick, then keyed); done in TX, unkey, key-up again.
- Columns at the TX switch: RX and TX frequency, mode, tone, split, power level, `Pmr171ChanUi_TxOff()`. Expected: a channel named, that channel in full (5 at the VFO's step 3); HERE, the new frequency with split off and the VFO's tone and power; RESTORE, the VFO's own in full; TX-off true only on 5.
- review-260e's 1-3 as written there, and a Makefile check that `chanui_set_on` has one caller (the apply).

## 6. What a user would notice, and what this can't cover
- Power 0 on a channel always means the VFO's own power; today stepping 9 to 5 keeps 9's. The menu calls 0 "as VFO" (chanui.c power names); review-260e 2 left the meaning to the owner.
- A move off a channel named in VFO mode puts the VFO's tones and power back and turns split off; changes made on the channel by the mode key or CAT are dropped at the move.
- A USB write to the channel in use retunes to the new record at once, as the menu's edit does; deleting it leaves for the next used channel or the VFO.
- Powering off on a channel comes back in VFO mode on the VFO's own settings. Keeping the channel across a power cycle would be a new feature, for the owner to decide.
- A key-up right after a transition waits one Tick; how long a Tick pass takes on the radio is not measured.
- Not covered: key-ups that skip the handler, `RadioManagement_Tune` (rm:798) and the sweep's `Tune(true)` (review-260e 6): their starts must also refuse while `want.set` or a scan runs. Until review-260e 6 is fixed, `chanui_tx_off` during a scan must still count the channel the scan is on, today's `on_scan` job (review-251 F2).
- Not covered: review-260e 4 (a CAT move during a scan lost at the stop) and 5 (0x42 through a tune), both the owner's call. A 0x42 asked during an SWR sweep is overwritten by the sweep's steps under "last writer wins"; keeping it (review-260c 3) needs the slot to skip moves while `ts.tune`.
