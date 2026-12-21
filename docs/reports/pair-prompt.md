# Pairing: a device paired by one OK on the radio (pair-prompt)

21 Dec 2026, job 8 of the USB control plan (#237, roadmap 55), #246. Branch `pair-prompt` from master 642cfbdf. No radio. Two jobs: the portable part (pair-prompt), then the radio side (pair-prompt-2).

## Done in the first job (6a464c1f, 34ca77a5)
- The pair prompt in `firmware/opctl/opctl.c`, with the control prompt's guards as they are (`opctl.h`: RIGHT pairs, LEFT refuses, a press within 300 ms of the first drawing or a held key is spent, 60 s refuses, a refusal holds off the next PAIR or CONTROL for 10 s; one prompt at a time across the ports).
- The paired list, `firmware/opctl/oppair.[ch]`: 8 records of 48 bytes (id as two u32, name 1-16 bytes, role guest or full, expiry). Remote sessions by role (`oppair_allows`), REMOTE (0xCD), protocol 1.10 (0xC8-0xCD, capability bit 30) in the C, Python and JS codecs, 6 new vectors.

## Done in the second job (the radio side)
- 5991dc67, the role check: `opctl_does` and `opctl_gate` in `firmware/opctl/opctl.c` say what a link message would do and whether its session may. Flashing is FW_UPDATE, UPDATE_BEGIN, UPDATE_CHUNK, UPDATE_END. Settings are SET_VALUE, SET_STEP, SET_TEXT, MEM_SET, CHAN_SET, KEY_SET, KEY_CLEAR and TIME_SET. The TX-protection rows are items 0x4000 + 169 (TX lock), 490 (TX range), 673 (watt protection), 426 (SWR trip), 437 (TX timer). Switching off is the low-voltage cutoff rows, 0x1008 and 0x4000 + 387. KEY is the panel (`OPPAIR_DO_PANEL`, new). ERROR 16 "not allowed" in `oproto.h`. 995be6ff: `docs/protocol.md` §2 6 and the ERROR list say so.
- 2caf0e8c, the store: `uhsdr_flash.c` keeps the records under the tag "PR" (0x5250, below the first variable address 0xAA01 as "KY" is) with the key slots' code, now taking the tag: `Pmr171Flash_PairGet` and `Pmr171Flash_PairPut`, slots 0-7, and a page transfer copies them as it copies the keys. 16 more flash words at most, within the page's room the first job counted.
- 07c6796a, the glue (`pmr171_oproto_glue.c`): PAIR, PAIR_LIST, PAIR_REVOKE and REMOTE go to opctl. The panel draws "Pair <name>" / "through the app?" / "RIGHT: pair   LEFT: refuse" (panel kind 5) with the control prompt's guards: the same `opctl_shown` at its first drawing, the same keys through `opctl_key`, the screen lit while it asks. The answer goes back as PAIR_RESULT from opctl. One list for both ports (`opctl_pairs`), read from the store at start. Changed slots are saved each pass, never while transmitting, a failed save tried again once a second. Every message passes `opctl_gate` before it acts: a refusal is ERROR 16 and nothing else. A full session's TX-protection change shows "<row> changed" / "by <client>, remote" for 3 s (panel kind 4). For the menu: `Pmr171Oproto_PairText` and `Pmr171Oproto_PairRevoke` (revoke saved next pass; that session's control ends at the next `opctl_poll`).

## Defaults I chose
- KEY (the radio's own keys over the link) is refused to every remote session, full too: the keys reach every menu, the low-voltage cutoff included, and the role check can't see through a menu walk. A full session changes settings by SET_*.
- TIME_SET counts as a settings write: the clock is what the records' expiry reads.
- The notice shows when the change is let through, before the setting answers: a refused value still shows it.
- Protocol minor stays 6 and HELLO_ACK doesn't set bit 30. The glue is in, but 1.10 follows 1.7-1.9 (#241, #243, #245, still open), the radio side has had no radio run, and the menu isn't in; set both when those merge and the radio rows below pass.

## Tests (on 07c6796a; host binaries only)
- `test_opctl` ok, with the new role checks: full (TX-protection rows shown, the row's name, settings and flashing yes, low-voltage cutoff and KEY no), guest (flashing, settings writes, the clock, TX-protection rows, KEY and the cutoff refused; PTT, STATE_SET and SET_GET allowed), local (every message as today).
- `test_flash_store`: 37/37 cases passed, the new paired-records case among them
- Glue cut tests built from the changed glue: setstate glue ok, link keys glue ok, modekey glue ok, send glue 74 checks 0 failed, cwtext glue 323 checks 0 failed, `test_opports` 0 failed.
- Fail without the change: the new opctl checks don't build without `opctl_gate`, `opctl_txprot_row` and OPE_NOT_ALLOWED; the new flash case doesn't link without `Pmr171Flash_PairGet` and `_PairPut`.
- Not run: the full host suite (the merge-check queue runs it). Firmware build and panelsim: not run, a merge check and a coordinator build were running (`pgrep` at 07c6796a), so the build is left to the coordinator. Text, data and bss are not known. The glue compiles only in the firmware build: it has not been compiled yet.

## Next
1. The firmware build (`tools/build-uhsdr.sh firmware-pmr171`) and its size line; fix anything it finds in the glue.
2. The menu: 8 rows under Links, "Paired 1" to "Paired 8" (`settings.c`, `ST_ACTION` with `ST_F_GLUE`, keys `ST_KEY_NONE` + 62 to 69, rows `ST_R_PAIR_*` after `ST_R_USB_CONTROL`), the text from `Pmr171Oproto_PairText`, a press arms and a second press calls `Pmr171Oproto_PairRevoke` (as `ST_R_TUNER_CLEAR` in `pmr171_uiapps_glue.c`). Then the settings tests' counts, and panelsim for the prompt, the notice and the menu.
3. The radio's clock for the expiry: no UTC getter is exported (`pmr171_crypt_glue.h` has only `Pmr171Crypt_TimeSet`), so `opctl_clock` is not called and an expiry is not checked on the radio yet.
4. UHSDR-menu items reached by SET_* (build-fixed ids) count as settings; whether any of them can switch the radio off is not known.

## Radio rows (receive-only; answer each yes or no)
1. In the app, pair a device. Does the radio show "Pair <name>" / "through the app?"? Press LEFT: does the app report refused, with nothing in the list?
2. Pair again after 10 s and press RIGHT: does the app report paired, slot 0, and list the device?
3. With "USB control" on Allow, does the pair prompt still show?
4. Restart the radio: does the app's PAIR_LIST still show the device (the store kept it)?
5. Mark a session REMOTE as a guest device: is SET_VALUE on "USB control" answered ERROR 16, with the setting unchanged?
6. As a full device, set "SWR trip": does the radio show "SWR trip changed" / "by <client>, remote" for about 3 s?
7. Revoke the device over the link (or, once it's in, in the menu): does the app's list lose it, and does a remote session using it drop to listen-only?
