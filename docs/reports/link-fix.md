# link-fix report

Brief: `docs/briefs/link-fix.md`. Branch `link-fix`: main repo last code commit 06f01bb4, fork ce3f1baf. No device used.

## 1. CAT 0x42 (main 9912c7fa, fork a9dcc7c5)
- Cause: the glue sent BAND held (fork `pmr171_chanui_glue.c`, old :392-:396), which opens the list from VFO mode (`chanui.c:382`); 0 acted only in channel mode.
- Change: `chanui_cat_mode` (`firmware/chanui/chanui.c:365`): 1 enters channel mode on the channel in use without the list (from VFO mode: the last channel, or the next in use after it; from the list: the one in use when it opened) and recalls it in channel mode; 0 leaves channel mode or the list for VFO mode. Refused in a scan, the channel menu, pick, name entry or a confirm; 2 and above ignored (the CAT dispatcher already drops them, `cat_dispatch.c:412`). Glue (`pmr171_chanui_glue.c:392`): refused in TX and with UHSDR's menu up; saves the VFO before entering from VFO mode.
- Tests: `test_chanui` t_cat (VFO, list from VFO, list from channel mode, channel mode, refused cases). 18 mutants (each line taken out): all killed, 13 by the test, 5 by the build.

## 2. CHAN_READ's lost frames (main 73772a32, 06f01bb4; fork 5c8b4c8e)
- Cause: the reply loop (fork `pmr171_oproto_glue.c`, old :935-:941) sent every frame at once and `link_send` dropped any that didn't fit `cdc_room()`, while `oproto_link_send` still said sent.
- Change: `oproto_handlers.room` (`oproto.h`) and a room check in `link_offer` (`oproto.c:1361`), so `oproto_link_send` returns false when a frame didn't go. `oproto_pager` (`oproto.c:1372`-:1400): a reply sent as the port has room, from the link's poll, its closing frame always last, ended by a closed link. Glue: CHAN_READ starts a per-port pager (`chan_item`, `chan_last`), pumped in `Pmr171Oproto_Poll` with 256 bytes kept for other replies; a CHAN_READ while one runs gets ERROR 7; a new HELLO ends it.
- How a client tells: nothing is dropped for room any more; a read cut by a closed link or a new HELLO has no CHAN_END (`docs/protocol.md` 0x65: read on from the last CHAN's index + 1).
- Other multi-frame replies: none loops as CHAN_READ did. MENU_READ already stops when room runs short (`menu_send`, fork glue :620) and MENU_END says where to go on; that MENU_END (:978) and the FT8 pushes (`ft8_push_state`, :722) still ignore the result, which is now truthful.
- Tests: `test_oproto` t_pager: 1000 frames through a 200-byte ring in order with CHAN_END last, never past the room; skipped indexes; the link closing mid-reply ends it with no CHAN_END and nothing more sent; a full ring makes `oproto_link_send` false. 25 mutants: 23 killed, 2 survive as equivalent for these frames (the message's `memset`, as item and last fill what's sent; `continue` after a skip, whose absence only ends that pump early).

## 3. Import channels from a client (main 2f85e927, c7704a27; fork ce3f1baf)
- Cause: no route existed. The table's action rows were refused on purpose: `mw_row_value` refuses kind 5 (ERROR 3), and `docs/protocol.md` said the operator runs them at the radio.
- Change: `mw_action_step` (`firmware/menuwalk/menuwalk.c:235`) for Import channels and Load channel sets, which the radio's page runs on a second press (`pmr171_uiapps_glue.c:2544`). The first SET_STEP +1 answers SETTING with new flag bit 2 and "Replaces every channel stored"; a second +1 on the same item from the same port within 15 s runs it (text Done or Failed). Other steps and values, rows, ports, late steps and TX (ERROR 7) take the question back. Fork `pmr171_menu_glue.c:316` `action_step`. Web: `Settings.run` shows the radio's question to the operator before the second step (`settings.js`, `settings-ui.js`). Defaults chosen: the client asks, as the radio's page asks with a second press; Load channel sets rides the same route.
- Tests: `test_menuwalk` t_action; 9 mutants, all killed (3 by the test, 6 by the build). `web/test/action-run.test.js` (3 tests).

## Checks
- `firmware-pmr171` (fork ce3f1baf, main c7704a27): rc 0, warnings 36, flash guard 59 checks 0 failed, layout, eeprom and nor ok, bank 1 70968 B free.
- `firmware-pmr171-rx`: rc 0, warnings 36, flash guard 59 checks 0 failed, layout, eeprom, nor and pins ok, bank 1 145056 B free.
- Host on 06f01bb4: test_chanui, test_oproto, test_opctl, test_opports, test_menuwalk 0 failed under `tools/capped.sh`. `node --test web/test/` on c7704a27: 282 pass, 0 fail.

## Radio rows that would confirm
1. CAT 0x42 1 from VFO mode, from the list and in channel mode; 0 from channel mode and the list; 1 with the channel menu up (nothing changes).
2. CHAN_READ of 1000 channels over USB and over Bluetooth: every CHAN, CHAN_END last; unplug mid-read, then read again.
3. Web Settings, Import channels: Run, the question, Cancel (nothing changes); Run and OK (channels replaced, Done).
