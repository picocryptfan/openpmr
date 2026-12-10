# keyslot-fix: report

Brief `docs/briefs/keyslot-fix.md`. Running record; Next at the end.

## Item 1, Key slot numbering
- Readers of the setting (config 620, 1-4, `settings.c`, fork `ui_configuration.c:582`): Crypt (`cryptlink.c`, took `slot - 1`), CRYPT_STATE (fork crypt glue, `slot - 1`, `docs/protocol.md` 0xA5: 0-3), Hop (fork hop glue: took the setting as the slot, the bug), the HFSS tile (shows the setting as "Slot N", as the Keys screen's "Slot 1-4"). KEY_SET and the web app: slot 0-3 on the link, shown as `slot + 1` (`web/keys-ui.js:26`). The stock's numbering: `docs/stock-firmware.md` says nothing of key slots, so not known.
- Fix (main 672413c9, fork e49f1d7d): `keyslot_index()` (1-4 to 0-3, else no slot) and `keyslot_load()` (Hop's master and info by the setting) in `firmware/keyslot/`; Crypt, CRYPT_STATE and Hop all go through them.
- Old stores: nothing moves. KEY_SET and the Keys screen always stored slot N at index N-1, and Crypt always read it there; only Hop read index N. After the fix, Hop uses the key the Keys screen shows under the setting's number: setting 4 now finds a key, and a pair that hopped on old firmware (both on slot N+1's key) hops on slot N's key once both are updated; one radio updated and one not won't hop together unless both slots hold the same key.
- Tests: `test_keyslot` (each setting 1-4 gets slot 0-3's master and id through `keyslot_load`; 0, 5 and an empty slot give no key), `test_cryptlink` (each setting 1-4 seals with slot 0-3's key, and another setting doesn't). Mutants, each killed: the `- 1u` taken out of `keyslot_index` (both tests), each of cryptlink's two `keyslot_index` calls, `keyslot_load`'s call, its master wipe. Hop's glue is fork code with no host build: its one call is `keyslot_load`.

## Next
Item 2, the store verdict in `tools/swd/run.py`.
