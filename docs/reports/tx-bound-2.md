# tx-bound-2: report

Brief: `docs/briefs/tx-bound-2.md`. Branches `tx-bound-2` here (from master `64b29b6`) and in the fork (from `abc81d6b`, tx-move-fix merged). No device runs.

## Result
- Here: `d66d604` (policy, tables, host tests), `777a370` (host test of the fork glue), `70d040c` (protocol doc). Fork: `9d9bfea5`.
- This unit (stock-ram record): table A 2, model 6, region ITU 2. The glue still hands the switch region 0 and no flags, as before, so no override fires inside any row on this unit.

## What each check refuses (reason text, 16 characters at most)
1. Filter agreement (`txp_check_tx`, `txp_hw_path`): each row names the band-pass entries and low-pass settings it was derived from (tx-bound's filter table) and its PA. At key-up the glue takes the switch's own selection (`Pmr171RfPath_Selection`: same variant, same flags as the switch) and refuses:
   - no selection (board variant or model not set): "Filter unknown", in all three TX ranges;
   - an entry no label is tied to (9: 219-230, 10: 230-330, 12: 480-700): "Filter not tied";
   - a tied entry that isn't the row's: "Filter mismatch";
   - a low-pass setting that isn't the row's (or one where the relays aren't in the path): "LPF mismatch".
2. Overrides: the check uses the entry actually selected, so when the model, region or flags move a row's entry (only the override above 108 MHz does: 118-174 gets entry 9, 330-480 gets 12), those rows refuse "Filter not tied" and the HF rows stay open. `test_txpath` walks every row's edges and 2000 points inside, for A 1-3, model 0-7, region 0-4 and all 8 flag sets, against `rfpath`'s tables and a separate table of where each filter is clean.
3. PA from the row: rows below 74 MHz on the HF PA, 118-174 and 330-480 MHz on the VHF/UHF one; Wide open takes the stock's ALL table (HF below 74 MHz). The key-up (`Pmr171TxPolicy_KeyUp`, `RadioManagement_SwitchTxRx`) stores the row's PA in `pmr171_tx_pa` for the TX-drive job; this image still drives neither PA pin. Tested against tx-bound § PA.
3b. Expanders: the 7 tune records (7.1, 70, 145, 145 FM, 435, 1296, 1296 on B) show expander 2 bit 3 high at 7.1-145 MHz and bit 4 high at 435-1296 MHz in receive. These are the only TX-side bits that follow the band. `expander_rx_band` lets just those two move in receive, at most one high at a time. Expander 1 bits 2 and 7 and expanders 5 and 6 bit 14 are also off their start-up level, but at one level on every band read, so they stay locked. Expander 4's TX bits are at start-up on every band.
   - Not read yet: 1.8, 3.5, 5.3, 10.1, 14, 18, 21, 24.9, 28 and 50 MHz, 118-144 and 146-174, 220, 330-430 and 450-480 MHz, and where between 145 and 435 MHz bit 3 hands over to bit 4.
4. DMR: `txp_dmr_bound` is now empty (the two fixed rows are gone), and `txp_check_dmr` refuses every frequency in every TX range with "DMR TX untraced". `Pmr171TxPolicy_DmrPtt` is the gate a DMR PTT calls first; nothing keys the module.
5. TX range (config id 490, menu "TX Range", list Filters / Regional / Wide open, Filters by default). Refusals name the choice: "Outside Filters", "Outside Regional", "Out of Wide open"; a bad stored value gives "Unknown TX range". Regional needs a region ("Pick region 1st"). Wide open is `TXP_WIDE_LO`-`TXP_WIDE_HI` (1-520 MHz, build-time `#ifndef` constants). It skips items 1-2's refusals but still needs a selection, and TX lock, the protection check and the relay rule still apply. The old region lock (id 432) is kept as Regional's mirror, so a saved "on" reads back as Regional. The setting reaches the protocol through the menu tree, and `docs/protocol.md` now names it.
- Widening as decided: 118-174 MHz replaces 144-148, and 330-480 MHz is one row, ending at 479 999 999 Hz, where the switch moves to entry 12. Both go through the checks above, with tests at their edges.

## Deviations, defaults
- Reason text: the brief's "DMR TX path not traced" is 22 characters. `test_txpolicy` holds every reason to 16 (the menu field), so it reads "DMR TX untraced".
- Until the model is set, TX is refused ("Filter unknown"), because the switch selects nothing then.
- Test expectations moved with the owner's widening or the new mask. In `test_tune`, the out-point 136 MHz became 117 MHz, since 136 MHz now sits inside 118-174. `test_txpolicy` got the new edges and the DMR rows. In `test_expander`, the locked-bit loop now skips expander 2 bits 3-4. The `simbus.h` glitch check lets those two bits move and counts two high at once as a glitch.
- Whether a check catches a fault was shown by breaking the tables, since the new API doesn't build against the old code. A VHF/UHF row put on the HF PA plus 16-30 MHz losing entry 6 made `test_txpath` fail (1 023 984 checks). The expander 2 receive mask widened to bits 1-4 made `test_expander` fail.
- No dependencies added, no permission changes.

## Checks (final commits: here `70d040c`, fork `9d9bfea5`)
- `make -C firmware check test`: exit 0, no FAIL line, 26 pass lines (new: `test_txpath`, `test_txp_glue`).
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, 37 warnings. Flash guard 59 checks, 0 failed; layout, EEPROM and pin checks ok (44 pins, all on the allow-list). `firmware-pmr171-negtest`: rc 0, 37 warnings.

## Docs now out of date
- `docs/reports/tx-policy.md` and `docs/reports/tx-bound.md` (rows, DMR rows), `docs/roadmap.md` item 20, `docs/hardware-reference.md` (expander 2 bits 3-4 in receive, the TX range), any user doc naming "Region Lock".

## Device steps (none run; for the owner's OK)
1. `tune` records at the bands not yet read (3b), read-only.
2. A tune record at 174, 220 and 330 MHz, to find where expander 2 hands over from bit 3 to bit 4.

## Next
- Item 6 (CW offset in the TX check, the web PING test, review finding 6): not started, no calls left.
- The glue still hands the switch region 0 and no flags. Once those are traced and passed, the check follows them with no change.
- The TX-drive job keys `pmr171_tx_pa` and no other PA, and can drive expander 2 bits 3-4 per band once step 2 shows the switch point.
