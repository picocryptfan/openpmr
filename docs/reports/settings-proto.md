# settings-proto: every menu setting and every key over the open protocol

Written 30 Nov 2026 by settings-proto. Brief: `docs/briefs/settings-proto.md`. Host only: no fork change, no build, no device.

## Commits (branch `settings-proto`, from 156fc67)
- 591a78f codecs (C, Python, JS) and vectors; 5c6b785, this report; then the protocol doc commit; 41e6226 web app; 98b87f6 fix found by the smoke (the Settings view's value cell set `dataset` by assignment; the smoke's menu check failed before it); then roadmap, coverage and this report.

## Items
1. Protocol 1.1 (`docs/protocol.md` §2, §3, §7). New ids: KEY 0x32, KEY_DONE 0x33, TEXT_STATE 0x52, TEXT_STATE_GET 0x53, MENU_READ 0x80, MENU_ITEM 0x81, MENU_END 0x82, SET_GET 0x83, SETTING 0x84 (also the push, flag bit 1), SET_STEP 0x85, SET_VALUE 0x86. Capability bits 10 settings, 11 keys, 12 text queue. TEXT_SEND flags bit 1 clears the queue first (empty text cancels within one keyer tick); a 1.1 radio answers TEXT_SEND with TEXT_STATE (speed, queued, room), pushed when the queue empties and at most twice a second. SET_STEP, SET_VALUE and KEY need control; a TX-related setting while TX is on or asked for is ERROR 7; out of range, read-only or unknown items are ERROR 3. Tests: vectors 51 good and 21 bad (14 and 9 new), read by all three codecs; the C test re-frames each one.
   - The CW view paces by the radio's queue once the radio sends TEXT_STATE (next word when it holds 8 characters or fewer), and Clear sends the cancel. Node test: "CW paces by the radio's queue, and clear cancels it".
2. Web app: `web/settings.js` (logic: menu read, step, set, search, push, backup and restore plan, the panel's keys), `web/settings-ui.js` (the Settings and Front panel sections). Settings: groups as open sections, search, each value as the radio's text, − and + steps, a number box and Set, TX and restart marks, pushes shown live. Front panel: the key map's keys (click presses, half a second held holds until let go, window blur lets go) and the encoder a step either way. Backup: the channel backup file gains `settings` with its own checksum once settings are read; Settings has its own Back up and a Restore that lists each change and leaves TX settings alone unless ticked. Demo radio: a made-up menu of 32 entries (5 groups, every kind, 8 TX-related, 2 needing a restart, 1 not shown now). Node tests (`web/test/settings.test.js`): menu read, step, set and refused value; TX busy and a push; keys refused listen-only and accepted with control; backup and restore.
3. SPECTRUM gains a trailing scale byte, sent only when not 0 (bit 0 calibrated dBm), so 1.0 frames are unchanged; the page labels its lines dBm or dBFS by it (the demo says dBm, the radio today sends nothing, so dBFS). §2 and §6 say a HELLO resets access to listen-only and a refused link can't raise the prompt for 10 s.
4. Roadmap 51-54 and the coverage rows "browser panel from a web app" and "settings and channel backup" point here.

## Choices
- Item ids are the radio's, read every session; the menu read is by position (first, count), like CHAN_READ. Kinds: group, list, number, on/off, info, action. Key ids are our own enumeration of the key map's names (§3), not the scanner's bit numbers, so another model maps its own matrix to them. The PTT key is not a KEY; a link's LEFT doesn't take control back. A held key is let go when control ends, the link drops, or after 5 s.
- Restore sets values (SET_VALUE), never steps; items this radio lacks or values out of its range are left out and counted.

## Checks
- On 591a78f (C and Python unchanged since): `make -C firmware check test` exit 0, oproto 51 good, 21 bad, 0 failed; pytest 32 passed. On 41e6226: `node --test web/test/` 30 pass, 0 fail. On 98b87f6: `web-smoke.js` all passed (first run on 41e6226 failed 3, the bug above); `make -C firmware hamlib` 33 of 33.
- Page: `web/` is 166 KB (10 files, +532 lines since 156fc67; two new files).
- STYLE.md: read its rule headings and bullets, not every line (budget); the sections use the page's own buttons, spacing tokens and plain labels.

## What the owner can try in the demo
1. Open `web/index.html`, Demo, ask for control and accept on the demo screen.
2. Settings: Read settings, search "gain", step RF gain, type 101 in it and Set (refused), Back up, change a few, Restore the file and see the list.
3. Front panel: press MODE (the mode moves on), hold UP, tune a step. CW: queue a long text and Clear; the demo stops at once.

## Fork glue (`settings-link`)
- Menu walk: number every `MenuDescriptor` from `ui_menu_structure.c` in order (groups 0, items by kind: MENU_ITEM, MENU_INFO; skip MENU_SEP, MENU_STOP); label from the descriptor; "shown now" from the menu's own visibility test. UHSDR has no TX-related or restart flag, nor min and max for most items: a table keyed by model and menu id gives them.
- Step and value: call the item's handler as the encoder does (`UiMenu_UpdateItem` path in `ui_menu.c`, value-change mode, n steps), and take the value text from the string the handler fills for the screen. SET_VALUE steps from the current value to the target through the same handler where no direct variable is known.
- Push: after each main-loop pass, compare each shown item's text with the last sent and push SETTING with bit 1 (a hash per item; a menu open on the screen is enough at first).
- Keys: put KEY events in the queue `firmware/keys` fills from the matrix, with hold as key down; the 5 s let-go and the end of control release it. TEXT_STATE: `firmware/cwtext`'s queue length and the keyer speed. SPECTRUM: scale 0 until the dBm calibration is in.

## Screen mirror (the radio's screen in the page)
- A new stream (capability bit 13): changed rectangles of the 320x240 RGB565 screen, run-length coded, marked dirty in the display driver's draw calls. A full screen is 150 KB: fine on USB and LAN, about 13 s on Bluetooth, so Bluetooth would get dirty rectangles at a low rate. Taps on the page would come back as KEY.

## Next
- Coordinator merges `settings-proto`; `settings-link` puts the glue above on the radio. No device steps here.
