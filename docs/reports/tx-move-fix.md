# tx-move-fix: no filter relay switched under power, every PTT source ended by the backstop and the take-back

Job of 30 Nov 2026 (brief `docs/briefs/tx-move-fix.md`), branch `tx-move-fix` here and in the fork. No device.

## Commits
- Here: `12025f9` firmware (rfpath, rtsrule, opctl and tests), `1ac3dc0` web keep-alive, `7758ad8` docs, this report.
- Fork: `cc871915` (all under `PMR171_BOARD`, the CAT parts under `PMR171_CAT`).

## Findings and fixes
1. Relay rule (review finding 2). `rfp_would_change(state, target)` (`firmware/rfpath`): would `rfp_apply` move a low-pass relay, the band-pass/path bank or expander 3 bits 2-3; a low-pass state not known counts as a move. `Pmr171RfPath_WouldSwitch` asks it for the same tune frequency `SetHWFiltersForFrequency` gets. In `RadioManagement_ChangeFrequency` in TX, after the bound check passes: a move that would switch is refused, the frequency stays, TX goes on, `df.tune_new` goes back to `df.tune_old`; `UiDriver_UpdateFrequency` re-reads it, so the display shows where TX is. Not applied while `SwitchTxRx` runs: the key-up's and unkey's own switch (bias off) has to set the TX filter. Test: `test_would_change`, 24 variants (A 1-3, B 0-7, region and flags as the glue) at every low-pass, band-pass and 70/74 MHz edge: the answer equals what `rfp_apply` then does, every low-pass edge is a move, a repeat never is (513 moves); the 960-variant sweep checks the same at each 50 kHz step. Fails without the function (new).
2. CAT hold (finding 1). `CatDriver_DropPtt()` clears the stock glue's and the FT-817 driver's PTT flags; called in the backstop's refusal and when `opctl_key` returns TX off (a take-back of a keyed link). `HandlePttOnOff`'s release then runs; the program's next PTT on goes through `Request_TxOn` and `SwitchTxRx`'s check. Not changed: LEFT while the link has control but isn't keyed leaves a CAT key-up alone (the review's fix names only `run(OPCTL_TX_OFF)` from `take_back`).
3. Idle close (finding 5). `rtsrule_idle`: a session (HELLO since DTR rose) with no packet of ours for 5 s; the glue then closes it as DTR falling (`rtsrule_close`, the line count, `link_closed`: opctl reset, `oproto_link_close`). After it RTS keys only after a new DTR rise. Test: `test_rtsrule` 4999/5000 ms, across the tick wrap, none without a HELLO or after a close. Found: the web app sent nothing while idle (no poll in `web/`), so this close would have dropped an idle page; `Session.pttTick` (every 50 ms) now sends PING every 2 s; node tests 30/30, no new web test (budget).
4. Notes. The dial after a refusal: both refusals restore it (item 1); `protocol.md` says so. Take-back starts the 10 s window (`take_back` sets `refused`, `refused_ms`); test "CONTROL right after a take-back" and "9.999 s"; the existing operator's-stop case accepted again 900 ms after a take-back, which this change refuses by design, so its new accept moved past the window (`w = b + OPCTL_REFUSE_MS`), assertions unchanged. Keep-alive edges 499/500 and 999/1000 ms were already in `test_opctl` (lines 169-194). CW offset in the TX check: not done (budget).
5. `oproto-fix.md` device step 2 is now the review's step 3.

## Paths that move the frequency in TX
All go through `RadioManagement_ChangeFrequency` and meet the bound check and the relay rule: `UiDriver_UpdateFrequency` from the main loop's `STATE_UPDATE_FREQUENCY` (encoder, spectrum click `ui_driver.c` 6465/6824/6846, stock CAT and FT-817 SET_FREQ, the link, refused earlier by `opctl_may_retune`), the same state's LO re-tune branch (temperature, CW), and the transverter display branch. `SetHWFiltersForFrequency` and `pmr171_rfpath_switch` have no other caller. `SwitchTxRx`'s own call is exempt (above).

## Checks (fork `cc871915`, here see last commit)
- `make -C firmware check test`: pass. pytest 32 passed. node 30/30.
- `make -C firmware hamlib`: fails to link `build/catsim` (`txp_dmr_bound` undefined: its line lacks `txpolicy/txpolicy_plans.c`); this job touched neither `txpolicy` nor the Makefile. Left for the coordinator.
- `tools/build-uhsdr.sh`: both rc 0 (bootloader 5, firmware 38 warnings, unchanged); `firmware-pmr171` rc 0, 37 warnings, layout, EEPROM and pin checks ok (merge-base count not measured: budget); `firmware-pmr171-negtest` rc 0 (its negative checks as expected; the "5 cases" line not read); `firmware-pmr171-boot` rc 0, 4 warnings. Logs in `~/Work/pmr171-wt/logs-tx-move-fix/`.
- `tools/pinmap/check.py`: 4/4 pass. panelsim: 0 new warnings, 5/5 scenes.
- Flash and RAM growth: not measured (budget).

## Device steps (owner there, dummy load)
1. Region lock off, key up in USB, turn the encoder across a filter edge inside the bound (e.g. 7.999 to 8.001 MHz on a variant-A-2/3 radio): no relay click, the dial goes back, TX goes on.
2. WSJT-X keyed through the stock CAT, set a frequency past the bound: TX ends, CAT reads PTT off; its next PTT keys only if the check passes.
3. Link keyed, CAT keyed too, the radio's PTT: both end.
4. Close the page with HUPCL off, open an FT-817 program on the port after 5 s: it gets replies.
5. Then the review's steps 1-4.

## Next
Coordinator: fix catsim's link line; CW offset in the TX check (roadmap 21); a web test for the 2 s PING; review finding 6.
