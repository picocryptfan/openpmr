# Pairing: a device paired by one OK on the radio (pair-prompt)

21 Dec 2026, job 8 of the USB control plan (#237, roadmap 55). Branch `pair-prompt` from master 642cfbdf. No radio.

## Done (commit 6a464c1f)
- The pair prompt, in `firmware/opctl/opctl.c`: PAIR raises a prompt of its own kind (`ask`) whatever "USB control" says. It has the control prompt's guards as they are: RIGHT/LEFT answer (`opctl.h:21`, OPCTL_KEY_ALLOW, OPCTL_KEY_REFUSE), a press within 300 ms of the first drawing or a held key is spent (`opctl.h:17`, checked in `opctl_key`), 60 s with no answer refuses (`opctl.h:16`, in `opctl_poll`), and a refusal holds off the next PAIR or CONTROL for 10 s (`opctl.h:18`). One prompt at a time across the ports; CONTROL while it asks gets busy. The answer goes back as PAIR_RESULT with the PAIR's sequence.
- The paired list, `firmware/opctl/oppair.[ch]`: 8 records of id (two u32), name (1-16 bytes, `?` for a byte the screen can't show), role (guest or full) and expiry (Unix s, 0 never). Each record packs to 48 bytes, two of the config store's 24-byte record parts, as a key slot's (`uhsdr_flash.c` `pmr171_key_to_page`), so the store can keep them the way it keeps key slots and a later LAN link reads the same records.
- How many fit: 8 records take 16 flash words of the 4094 a store page holds for records. A page transfer keeps at most 1023 variables (`config_storage.h:20`) plus the 4 key slots' 8 words, so the 16 fit with room. The store glue for them (a record tag beside "KY", the page transfer copying them) is not written: see Next.
- Roles, `oppair_allows` and `opctl_allows`: local sessions may do everything, as today. A remote guest may not flash, write settings or change the TX-protection rows. A remote full session may, and gets "yes, show it" for each TX-protection change. No remote session may switch the radio off. A remote session that isn't paired gets no control (ACCESS listen-only, reason 7) and no list. A paired one gets control without a prompt (reason 8), never through USB Allow. Revoking a device, or its expiry passing, ends that session's control at the next `opctl_poll`.
- Marking a session remote: REMOTE (0xCD) with the device's id, sent by the app for a client it relays, once a session, before CONTROL or PAIR. The radio can't verify it until the hub (job 7) signs it. Because of that, a remote session never gets the ids in PAIR_ENTRY.
- Protocol 1.10, `docs/protocol.md` §2 items 5-6, §3 rows 0xC8-0xCD, §7. Capability bit 30. It follows 1.7 (#241, 0xA7), 1.8 (#243, 0xA3, bit 21) and 1.9 (`ctl-scan`: 0xAF, 0xC0, bit 22, read from its worktree). None of them uses 0xC8-0xCD or bit 30.
- Codecs: C (`firmware/oproto`), Python (`pmr171/pmr171/oproto.py`), JS (`web/oproto.js`). 6 new good vectors in `vectors.json`, written by `pmr171/tests/test_oproto.py`. PAIR_REVOKE needs control.

## Defaults I chose
- 8 slots. 16-byte names. The id is two u32, because the JS codec has no u64 field.
- The code's OPROTO_MINOR stays 6, and HELLO_ACK doesn't set bit 30, until 1.7-1.9 merge and the glue is in.
- The pair prompt leaves the link's access as it was. Pairing the same id again replaces its record.

## Tests (on 6a464c1f)
- `test_opctl` ok: store record bytes and round trip, full list, expiry, Allow still prompts, the 300 ms, hold, 60 s and 10 s guards, busy, remote paired/unpaired/guest/full/revoked/expired, the list without ids, revoke over the link, list full. `test_oproto` and `test_opports`: exit 0. pytest `tests/test_oproto.py`: 23 passed. node `web/test/`: 333 pass, 0 fail.
- Fail without the change: the new C tests don't build (no OP_PAIR, oppair), the Python test fails (no T.PAIR) and so does the JS test (O.T.PAIR undefined). The web vector count went from 125 to 131 for the 6 new vectors.
- Not run: the full host suite (the merge-check queue runs it). No firmware build (`tools/build-uhsdr.sh firmware-pmr171`): a merge check was running, and the call budget ran out. Text, data and bss are not known. No panelsim either: there is no prompt or menu drawing to show yet.

## Next (glue, not written)
1. `pmr171_oproto_glue.c`: route PAIR, PAIR_LIST, PAIR_REVOKE and REMOTE to `ctl_msg`. Draw "Pair <name> through the app?" when `ctl.ask == OPCTL_ASK_PAIR`; `panel_draw` today only has the control text. Call `opctl_pairs` and `opctl_clock` once a pass. Save the slots in `ctl.dirty`, then clear it.
2. Gate messages in the glue by `opctl_allows`: FW_UPDATE and UPDATE_* are flash; SET_* and MEM_SET/CHAN_SET/KEY_SET/KEY_CLEAR are settings; the five TX-protection setting ids are TX protection, with a notice on the screen when the answer is _YES_SHOW; KEY with the power key is power off. Then set bit 30 in HELLO_ACK.
3. Store: a "PR" record tag in `uhsdr_flash.c` beside "KY", copied at a page transfer, and a host test as the key slots have.
4. Menu: Links > Paired devices, one row per slot with revoke. Then panelsim for the prompt and the menu, and the firmware build's size line.

## Radio rows (receive-only, once the glue is in)
1. In the app, pair a device. The radio shows "Pair <name> through the app?". Press LEFT: the app reports refused, and nothing appears in the list.
2. Pair again after 10 s and press RIGHT: the app reports paired, slot 0. The device shows in the radio's menu and in the app.
3. With "USB control" on Allow, the pair prompt still shows.
4. Revoke the device in the radio's menu: the app's list loses it, and a remote session using it drops to listen-only.
