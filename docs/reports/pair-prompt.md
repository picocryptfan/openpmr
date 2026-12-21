# Pairing: a device paired by one OK on the radio (pair-prompt)

21 Dec 2026, job 8 of the USB control plan (#237, roadmap 55), #246. Branch `pair-prompt` from master 642cfbdf. No radio. Three jobs: the portable part (pair-prompt), the radio side (pair-prompt-2), the keys, the menu and the clock (pair-prompt-3).

## Done in the first job (6a464c1f, 34ca77a5)
- The pair prompt in `firmware/opctl/opctl.c` with the control prompt's guards (RIGHT pairs, LEFT refuses, 300 ms and held-key guards, 60 s refuses, 10 s hold-off after a refusal, one prompt across the ports). The paired list `firmware/opctl/oppair.[ch]`: 8 records of 48 bytes. REMOTE (0xCD), protocol 1.10 in the C, Python and JS codecs, 6 new vectors.

## Done in the second job (5991dc67, 995be6ff, 2caf0e8c, 07c6796a)
- The role check `opctl_does` / `opctl_gate`, ERROR 16; the records in the settings store (tag "PR", `Pmr171Flash_PairGet` / `_PairPut`); the glue: PAIR, PAIR_LIST, PAIR_REVOKE and REMOTE, the pair prompt (panel kind 5), the change notice for a full session's TX-protection change (panel kind 4), `Pmr171Oproto_PairText` / `_PairRevoke`.

## Done in the third job (89634169, 18efaf5a)
- KEY for a full remote session: allowed (`oppair_allows`, `firmware/opctl/oppair.c`); a guest still gets ERROR 16. The ways to switch the radio off, as the code shows them:
  - The power key: not reachable over the link. `key_code` (`pmr171_oproto_glue.c:631-642`) maps no link key to it, and `Pmr171Power_Poll` (`pmr171_power_glue.c:42`) reads its own pin, which `ui_driver.c:8510-8515` acts on. Nothing to refuse.
  - The low-voltage cutoff rows, "Low voltage cutoff" (`settings.c:443`, link id 0x1008) and "Low voltage at" (`settings.c:445`, 0x4000 + 387): SET_* from any remote session was already ERROR 16; now an edit made on the radio's page is refused while the link's keys come from a remote session. The page shows "Not from a remote session", as it shows its other refusals (`page_set`, `pmr171_uiapps_glue.c`). The mark (`lk_remote`) is set by each KEY from a session that may not switch off (`keys_remote`), cleared by a KEY from one that may, by any of the radio's own keys or the hand mic's (`pmr171_keys_glue.c`, after `km_phys = bits`), and when control ends (`link_keys_poll`).
  - The cutoff acting itself (`ui_driver.c:5548`) and the power-key-at-start paths (`ui_driver.c:7702`, `:7726`): not reachable by link keys. No other settings row or action switches off: the action rows are CW keyer, Clear tuner memory, Firmware update, Import channels, Load channel sets, Track satellite and the new Paired rows.
  - CAT 0x0C switches the radio off (`pmr171_cat_glue.c:549`, `ui_driver.c:5137`). CAT is the computer's own protocol, with no remote session in it, so this job left it as it is. Whether a remote user can reach CAT through the computer depends on the companion app: not known.
- The Links menu: 8 rows "Paired 1" to "Paired 8" (`settings.c`, `ST_ACTION` with `ST_F_GLUE`, keys `ST_KEY_NONE` + 62 to 69, `ST_R_PAIR_1` to `_8` after `ST_R_USB_CONTROL`). The text is `Pmr171Oproto_PairText` ("name, full", "empty"). The first press arms with "Revokes this device: press again", the second calls `Pmr171Oproto_PairRevoke` and shows "Done" or "Failed". panelsim got stand-ins for the four new glue calls (`tools/panelsim/main/scene.c`).
- The clock: `Pmr171Crypt_UtcS` (`pmr171_crypt_glue.c`) gives the one time base (TIME_SET, the RTC, GPS: `hs_utc_valid`, `hs_utc_ms`) as Unix seconds, or 0 while no source has set it. The glue calls `opctl_clock` on each pass, so an expired record no longer matches. With the clock unset, expiry is not checked (`oppair.c:47`).

## Defaults I chose
- A full remote session keeps the keys (the coordinator's call). The page refuses only the two low-voltage rows to them. The refusal is tied to whether the link's keys came from a remote session, not to which key made the edit: a dial turn on the radio while the mark is set is refused too, until any of the radio's keys is pressed.
- A link SET on a Paired row: what it does was not traced (menuwalk gives it `MW_K_ACTION`). PAIR_REVOKE is the link's way to revoke.
- TIME_SET counts as a settings write. The notice shows when the change is let through, before the setting answers.
- Protocol minor stays 6, and HELLO_ACK doesn't set bit 30, until #241, #243 and #245 merge and the radio rows pass.

## Tests (host binaries only)
- On 89634169: `test_opctl` ok, with the new checks (full: KEY yes, its keys refused the rows that switch off and no others; local: as today). With 07c6796a's `oppair.c` it fails at test_opctl.c:490 ("opctl: FAILED"). `test_settings` 6433708 checks, 0 failed; `test_menuwalk` ok; `test_uiapps` 67786 checks, 0 failed; modekey, setstate, send (74), opports, uikeys (11124), keyer (249) and cwtext (323) glue tests 0 failed.
- On 18efaf5a: `test_linkkeys_glue` ok, with 3 new checks of the mark (set by a remote session's KEY, cleared by a local one's, cleared when control ends). On 89634169 the glue's first form failed to build in this cut test (`lk_remote` undeclared); 18efaf5a fixed that.
- `test_flash_store`: built at 89634169, it did not finish within 120 s twice (load about 13-22 on the machine). This job didn't change its sources. Whether it hangs or is only slow under load is not known: the merge-check queue's run will settle it.
- Not run: the full host suite; the firmware build and panelsim. A merge check and a coordinator build were running at the start (`pgrep`), so both are left to the coordinator. The glue changes compile only in the firmware build, and that build has not run them yet. Size line: not built.

## Next
1. The firmware build (`tools/build-uhsdr.sh firmware-pmr171`) and its size line; then panelsim for the pair prompt, the change notice and the Links menu's Paired rows (their goldens may change).
2. `test_flash_store`'s run in the merge-check queue (above).
3. UHSDR-menu items reached by SET_* (build-fixed ids) count as settings; whether any of them can switch the radio off is not known.

## Radio rows (receive-only; answer each yes or no)
1. In the app, pair a device. Does the radio show "Pair <name>" / "through the app?"? Press LEFT: does the app report refused, with nothing in the list?
2. Pair again after 10 s and press RIGHT: does the app report paired, slot 0, and list the device?
3. With "USB control" on Allow, does the pair prompt still show?
4. Restart the radio: does the app's PAIR_LIST still show the device, and does Settings, Links, "Paired 1" show its name and role?
5. Mark a session REMOTE as a guest device: is SET_VALUE on "USB control" answered ERROR 16, and KEY too?
6. As a full device, set "SWR trip": does the radio show "SWR trip changed" / "by <client>, remote" for about 3 s?
7. As a full device, walk the menu by KEY to "Low voltage cutoff" and press RIGHT: does the page say "Not from a remote session", with the row unchanged? Press a key on the radio, then change it there: does it change?
8. In Links, press "Paired 1" twice: does the app's list lose the device, and does a remote session using it drop to listen-only?
