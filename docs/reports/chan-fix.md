# chan-fix: channel mode's way out, saving, and the hints on the screen

Brief: `~/.local/state/openpmr/briefs/chan-fix.md` (21 Dec 2026). Branch `chan-fix`, from master 55747a5f.
No radio was used. Code commit 9add8d92.

## 1. A/B back to the VFO

- The route from the panel to chanui is whole on master: `pmr171_keys_glue.c:258-275` picks
  `UK_S_CHAN` or `UK_S_LIST` while chanui owns the keys, `uikeys.c` `uk_route` gives A/B (code 12,
  `uk_chan_codes`) to chanui in both, the glue's `Pmr171ChanUi_KeyEvent` (was line 247) queues
  `CUI_K_AB`, and `chanui_key` in `CUI_CHAN` leaves (was line 423). `test_uikeys` already checked
  the route (`test_uikeys.c:479`); the double-press filter is off while chanui owns the keys
  (`pmr171_keys_glue.c:222`). Nothing in it drops A/B that I could find by reading.
- Cause found: `chanui.c` `chanui_key` took A/B only in `CUI_CHAN` and with the list up. In the
  states channel mode reaches from there, A/B did nothing: the pick (LEFT or RIGHT, the red
  number), the name entry, the channel menu (MENU), an edit and the clear or save-over question.
  BAND held does not leave either: in channel mode it opens the list, by design.
- Whether the owner was in one of those states when A/B did nothing is not known: the probe read
  `CUI_CHAN`, list 0, after the fact. A probe of `cui.state` right after a refused A/B, or the key
  log (`pmr171_keylog.last`), would settle it.
- Fix (9add8d92): A/B leaves to the VFO from every state but the VFO and a scan, nothing stored or
  cleared on the way (`chanui.c`, `chanui_key`). The glue's key map moved into chanui as
  `chanui_key_of`, so the host test checks it.
- Test: `test_chanui.c` `t_chanfix`: A/B from each of the six states gives `CUI_A_LEAVE` and VFO
  mode; from the list's name entry back to the VFO; the key map, code by code.

## 2. Saving a channel

- The list's save (BAND held, MENU on an empty line, MENU through the name entry) stores on the
  host model: `t_list` had it and `t_chanfix` checks it again, then MENU goes to the new channel.
- On the radio a save goes to `pmr171_chan_glue.c`, which refuses when the store is closed after
  boot faults (`Pmr171Chan_Init`, "CH STORE CLOSED"), read only ("CH STORE READ ONLY"), full, or the
  flash write fails ("CH NOT SAVED"); chanui then shows "Not stored: the channel store refused it".
  Which of these happened at the sitting is not known, and nothing in the code paths I read refuses a
  save the host model takes. Next step: on the radio, after a refused save, read `ui_driver.c:8354`'s
  note on the screen, or probe the glue's `cs_open` and `chanstore_readonly(&cs)`.
- The A/B gap above also ended a pick or name entry with nothing said; it now goes to the VFO.

## 3. Ways in and out, and the channel number

- The channel number is now at the start of channel mode's line ("CH006 SIMPLEX"), in the line's
  colour, no longer green at UHSDR's MEMORYLABEL; the glue no longer draws there (`draw()`).
- Hints, each only when it fits whole on the 40-character line:
  channel mode "A/B: VFO  MENU: menu"; the pick "Store in CH006? SIMPLEX  MENU: yes" (the line is
  red now, as the number was); the list "MENU go  RIGHT menu  LEFT close  A/B VFO" on a used line,
  "MENU save the VFO  LEFT close  A/B VFO" on an empty one.

## 4. Scanning

- The scan line ends in "L:down R:up" (LEFT and RIGHT skip that way). "SCAN channels" is now
  "SCAN chans" so the hint fits with a frequency of 100 MHz and up.

## Tests (commit 9add8d92)

- test_chanui 0 failed; test_uikeys 11111 checks, 0 failed; test_memmap ok.
- Changed assertions: the four exact scan lines in `test_chanui.c` (lines 146, 148, 426, 429) now
  carry the hint and "chans". No assertion was dropped.
- Fork build: not run (owed, see below).
- panelsim: not run. Its stubs replace the chanui glue (`tools/panelsim/main/stubs.c:391`), so it
  can't show these screens; a merge check was also running.

## Left for the owner or later

- Picking a band does not leave channel mode, though `docs/keys-plan.md` line 65 says it does:
  BAND pressed reaches chanui and is dropped. Not changed here (keys-fix holds the keys).
- Docs made out of date, where they quote the old pick, list or scan lines:
  `docs/screen-mockup.html`, `docs/reports/mockup-chan.md`, `docs/reports/chan-list.md`.
- Fork build owed: `tools/build-uhsdr.sh firmware-pmr171` waited 10 min on a merge check's build lock and was stopped (group 2249866), so nothing was left waiting on it. Run it before the merge check.

## Next

- Device check (no radio in this job): 1. BAND held, MENU on an empty line, MENU: the list shows
  the channel. 2. MENU on it: the line reads "CHnnn name  A/B: VFO  MENU: menu". 3. RIGHT, then A/B:
  back to the VFO. 4. MENU, then A/B: back to the VFO. 5. LEFT held: the scan line shows "L:down R:up".
