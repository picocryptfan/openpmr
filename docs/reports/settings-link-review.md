# settings-link-review-1: review of the settings link

Reviewed main 7617a469..f45842d5 and fork 550d0422..20f6ac20, by the diffs. No build or device run. Each finding below gives its severity and a one-line fix.

1. Old backups (fix soon, web only). `web/settings.js:79` `match()` falls back to the last label segment. 10 of the 23 removed UHSDR items match no table label: BACKLIGHT, LCD Auto Blank, Key Beep Volume, both VSWR items, Scan On a Signal, Scan Wait After, Scan Time on Signal, Scan Stop Level, Scan Priority Channel and Clock Source ("Transmit Disable" is TX Lock's twin and harmless). A version 1 file therefore drops Brightness, Screen sleep, Key beep, SWR trip, five scan settings and Clock. `web/settings-ui.js:125` reports only "N in the file this radio does not take are left out", with no names and no reason, so the brief's item 3 ("restores or says plainly why not") fails for these rows. Fix: a version 1 alias list from the 23 old labels to the table's store ids, and name the settings left out.
2. SET_DESC past the end (minor). Asked with `from` past a row's choice count, `Pmr171Menu_Desc` (`pmr171_menu_glue.c:339`, `settings.c:201`) replies SET_DESC_R with from > count. Its own C decoder rejects that reply (`oproto.c:657`), and `descParse` (`web/settings.js:17`) takes it. Fix: answer ERROR 3 when a table row's `from` exceeds its count.
3. Vectors (minor). `firmware/oproto/vectors.json` has no entry for 0x87-0x89, so the C, JS and Python codecs are never checked against each other on the new messages. Python doesn't know 0x87-0x89 at all. `descParse` (`web/settings.js:22`) takes a name cut short without complaint. Fix: add good and bad vectors (a cut name, names past the count, a 9-byte unit) and a length check in `descParse`.
4. Why a refusal happened (minor). `Pmr171UiApps_RowSetLink` (`pmr171_uiapps_glue.c:322`) turns a TX policy refusal of TX range or Region into ERROR 3. The web page then says "not a value it takes", and the radio's own reason ("The TX policy refused that range") is lost. Guess, not checked: the policy may never refuse a value inside the range. Fix: a distinct code or text for the policy's refusal, or a note in `docs/protocol.md`.
5. Docs (minor). `docs/protocol.md:136` still says SET_VALUE outside min to max gets ERROR 3, which now holds only for UHSDR entries, since table rows are clamped. `:138` still describes the version 1 backup. Add a clause to each, plus the two docs the job report names (`docs/settings-map.md`, `web/README.md`).
6. Tests (minor).
   - The C host tests check the rules themselves: `test_table` (TX busy, clamp, action refused, ids, order) and `test_desc` (every row paged at 64, all choices, unit and help). They would fail if those rules broke.
   - No host test covers the glue: `row_change`, the 7-or-3 mapping in `RowSetLink`, or `row_set`'s second TX check.
   - `web/test/pages.test.js` tests `demo.js`'s copy of the rules, not the firmware, so it would not catch a firmware regression.
   - The device check covered the clamp (SWR trip 99 read back 10) but not a TX row while PTT is asked for, which needs a key-up and the owner.

Checked and sound:
- Write paths. SET_STEP and SET_VALUE on a table row run through two checks:
  - `mw_row_value` and `mw_row_steps`, with the link's `tx_busy()` (TX or link PTT): ERROR 7 on a TX row, the value clamped to the row's range, ERROR 3 for an action, info or text row.
  - `row_set`'s own check on `txrx_mode` or `ptt_req`.
- SET_TEXT answers ERROR 3 for every id.
- `oproto_needs_control` keeps all three writes away from listen-only links.
- UHSDR entries keep their old path. The removed ids aren't in the walk, so they answer ERROR 3.
- The SWR trip can't be set to off over the link (range 2-10), and a restore checks min to max before it sets anything.
- Lengths. Each length-led field is checked before it's read. The names walk stays inside its bytes. The unit is at most 8 bytes and the text at most 32. `st_desc` stays inside `room` and its 256-byte buffer. An unknown id gets ERROR 3. The longest unit in the table is 2 bytes.
- Other users of the removed items. Nothing else in the fork, `pmr171/` or `web/` used them: `PAGES` is gone, and `pmr171_menu_glue.c:31-34` still lists the removed CONFIG ids as TX items, which does no harm. The radio's page knob steps from the stored value (`uiapps.c:200`), so a link write is never overwritten by a value the page held earlier.
- Bank 1. The merge brings no firmware code: `firmware/fwupdate` is identical to master, and `su_held` is already on the branch. The fork's `pmr171` adds only the release name, test.3 to test.4, the same length. The 412 B margin binds the next firmware job, not this merge.
- PUSH_ITEMS. About 451 UHSDR entries plus the table's rows and groups fit under 680.

Verdict: merge after fix 1. It's web only and needs no rebuild. Fixes 2 to 5 can go in job 3.
