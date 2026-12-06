# confirmlocal-1: only the radio's own keys answer the update questions

Job of 5 Dec 2026 (brief `docs/briefs/confirmlocal-1.md`), branch `confirmlocal` in both repositories. Mid-job the coordinator changed item 1 to the owner's new aim (an update goes ahead after a 5 s notice; a radio key cancels); this job's budget held only the part both aims share.

- Gap: a link's KEY set `lk_code`, fed through the key scan as a press, so a client with control could answer, cancel or run out either question (`Pmr171Update_Key`, ROM and serial).
- Fix (main 6b3a445b, fork 52791fca): `fu_local_only` (on while `fu.up`, both questions) and `Pmr171Update_Up`. While it is on: `key_msg` answers ERROR 7 and lets go of the link's key; the link's held key and turns are dropped in the scan; `keys_panel_only` drops any event whose press was not the panel's (a hold from before too); queued presses carry a link mark and are dropped in `Pmr171UiKeys_Poll`. Physical keys are as before; link keys work again once it closes. This is part (b) of the new aim and stays valid under it.
- SWD key word (6b3a445b, 52791fca): `0x38000020` in SRAM4 (its own cache line; the stock mark is at `0x38000000`), `0x4B59` top half, kind in bits 8-15 (1 press, 2 long), code in bits 0-7. Cleared at boot, read once a key scan (with a cache invalidate), cleared once taken, its key OR'd into the panel bits (`keys_swd_step`). Default chosen: a fixed address, so the row needs no ELF.
- Row `key --write --key N [--long]` in `tools/swd/run.py` (c8bbb625, 2f08c44b): reads, writes the word, waits 500 ms, reads (0 = taken, else exit 3), always writes 0; only a key word or 0 at that address passes `check_ops`; the RAM rows' guards. Line in `docs/device-runs.md`.
- Tests on 6b3a445b: test_keys ok (new `test_panel_only`, `test_swd`), test_fwupdate ok (gate on and off through cancel, Yes, timeout), test_serupd PASS, test_uikeys 12302/0, test_oproto 0 failed. On 2f08c44b: `tools/swd` `-k "key or rom_dfu"` 20 passed; the full `tools/swd` suite was cut off by its 280 s cap at 31% with the CPU at 99% (not a failure, not a pass).
- Not run: `tools/build-uhsdr.sh firmware-pmr171` waited on the build guard (CPU 99%) for the whole job and was stopped unbuilt, so the glue (fork 52791fca) is not compile-checked: warnings, bool order, flash guard and `check-pmr171-layout.sh` all owed. No host test reaches `key_msg`'s ERROR 7 or the queue mark (glue only).
- No scene: no screen changed. Nothing under `web/`, the store, the writer, sectors 0 and 10-15, option bytes or EEPROM touched.

## Next

1. Build fork 52791fca through `tools/build-uhsdr.sh firmware-pmr171` (warnings 37, bool order 0, flash guard), `tools/check-pmr171-layout.sh` on its ELF; full `python3 -I -m pytest -q tools/swd` with a cap above 280 s.
2. The new item 1 (a): FW_UPDATE and UPDATE_BEGIN go ahead after a 5 s notice page (who, what, "any key on the radio cancels", seconds left); a physical key cancels with today's refusal; guards kept. `fu_local_only` already gives (b) for the notice.
3. (d) `web/` dfu-flow.js and the serial flow's step text and tests; panelsim scenes for the notice.
4. (c) "Confirm updates on the radio" setting (default off), if the settings table takes it without a store format change.

# confirmlocal-2 (in progress)

- Notice: core main 2c352b99, glue fork 66ee5ed5; host tests pass; panelsim, web, build next.
