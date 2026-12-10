# radio-check-4: master's build on the radio, receive only (10 Dec 2026): STOPPED at the call budget

Brief `docs/briefs/radio-check-4.md`. Build `merge13-dd728482.elf` (master cf050f19, fork dd728482). Run 17:04-17:12 UTC (one detached script, `all.sh`, log `run1.log`; scratch and evidence in `$CLAUDE_JOB_DIR/tmp/rc4/`, not committed). Receive only: no PTT, long 1-4, TUNE, `.`; CAT sent: 0x0A, 0x0B, 0x2D, 0x2E, 0x10, 0x18, 0x19, 0x1A, 0x24, 0x26, 0x2A, 0x1B, 0x28, 0x42, 0x44, 0x49 only. No key-up.

## Rows
1. Install: install phase exited 0 (flash-boot-test --write, then symbol, diag, link, flash-state). `pmr171_calib_imported` read: 1 (1 = imported). diag line: "problems: none". Link and flash-state evidence not read by me.
2. radio-check-3's rows 2-4 (modes, power, settings, USB control restart; key rows split, rx, rx2, panels; CAT cat, cat2): every phase exited 0 (a failure stops the script). Their results were NOT compared against radio-check-3's, because the budget ran out: not known whether each equals. Seen in the log: CAT 0x10, 0x19, 0x1A, 0x26, 0x24, 0x2A, 0x18 each echoed and read back (cat2: NR, NB, XIT, filter each read back the value sent); A=B x10 answered 10/10, echo 2.8-3.0 ms (one 15.0), 0x0B 6.0-9.0 ms.
3. CAT 0x42, 0x44, 0x49: FAIL or not shown.
   - 0x42 d0 1, then 0, then 2: each echoed. The chanui state (`cui.lto_priv.0`, word 0 byte 0) read 7 (CUI_LIST) and its list byte 1 at the start and after every step; the link's RX Hz did not change. So the VFO/channel switch did not show. Likely cause, not checked: the channel list is up and cat-unknown says 0x42 does nothing with a list up. Why the list is up is not known (key rows of this run, or the start state: no read before them).
   - 0x44 for channel 0 and 5: answered, 26 bytes, first two bytes the channel number (0000, 0005). PASS.
   - 0x49 d0 1 and 0: each echoed. `pmr171_hop_on` (1 byte) and the Hop setting (id 624) read 0 after "on": Hop did not turn on, or the symbol is not the running state (not checked). FAIL as read.
4. Import channels: FAIL (the row did not run to the import). Before the first SET_STEP the client's CHAN_READ of 100 channels got only 12 CHAN frames and no CHAN_END in 15 s (t of CHAN frames, first, last, and the log's last: 12 0.02 0.037 0.037 s). `SET_STEP` on item 4105 was never sent; no sector 14 read was made (nothing to delete). Cause not known; what would settle it: CHAN_READ with a smaller count, and a read of the link's inbox cap or the radio's send queue.
5. Receive on 40 m USB and 2 m FM: NOT RUN (script stopped at row 4). Final phase also not run.

## State left
Radio on this build, receive only. Last tune: 3.503 MHz USB (CAT mode 1), not the 3.503 MHz LSB the brief wants. Hop reads off, split and RIT/XIT off as of the end of the key rows (STATE line "panels end"), "USB control" not changed by me. The channel list reads up. Store valid: not checked.

## Next (exact)
1. Read `cui.lto_priv.0` byte 0 now; if 7, press MENU (key 10, receive-safe) and read it again; find out what opened the list.
2. Rerun 0x42 (1, 0, 2) with state 0 first, and 0x49 with a read of HOP_STATE (0xA4, pushed after HELLO) instead of the symbol.
3. CHAN_READ in steps of 10 to see where it stops; then the import (two SET_STEPs on 4105), the sector 14 counts (`save-store --store-dir`, delete after), `rc4.py rx2`, `final`, `diag`.
Scripts: `rc4.py`, `rc4.sh`, `all.sh`, `rc4.elf` (scratch copy of the ELF with four added symbols) in the scratch folder.
