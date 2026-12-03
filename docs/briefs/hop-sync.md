# hop-sync: the time base, TIME_SET, sync bursts, the hold and parking, the GPS pulse, test 8

Agent: pmr171-dev, Opus high (hopping, timing). Call budget 40, hard: about 5 for reading, 12 for item 1, 10 for item 2, 6 for item 3, the last 7 for the checks and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:29 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/hop-sync`, branch `hop-sync` (main only; the fork is not changed), from master 401d211 (local; your branch push carries it). Read `docs/hop-crypt-design.md` lines 38-45 (the key, sub-keys), 67-108 (hopping: the pattern, the time base, the dwell, the channel set) and 109-141 (settings, protocol, tests), and line 150 (this job); `docs/reports/hop-core.md` (all, about 30 lines). Search, don't read whole files: `firmware/hop/hop.h` (slots, `hop_begin`, the over and TX dwell calls), `firmware/gps/gps.h` (what NMEA gives), `firmware/packet/afsk.h` and `ax25.h` (the 1200 baud frame), `firmware/crypt/crypt.h` (HKDF, Poly1305 or HMAC for the burst tag), `firmware/oproto/oproto.h` and `oproto.c` around HOP_STATE (0xA4), `web/oproto.js` (search `HOP_STATE`), `docs/protocol.md` (search "HOP_STATE").

## What to do

1. **The time base** (`firmware/hop/hopsync.c,h`, host-tested): one clock that gives UTC ms from a local tick count and an offset, and which source set it (G, A, B or -). GPS: an NMEA second plus a pulse edge sets the offset, with jitter filtered and a pulse that disagrees by more than a guard ignored. The apps: TIME_SET's UTC less half the round trip. Bursts: the slot number from a burst whose tag passes, for that over. The Hop time setting picks the order (auto: GPS, then the app, then bursts; GPS only; bursts only). Drift: the clock runs on the local tick between fixes; say the guard it needs at each rate.
2. **Sync bursts, the hold and parking:** the rendezvous channel = one channel of the set picked with HKDF(master, `rendezvous`); the burst's bytes (slot number, key id, a 64-bit tag over the rest under the rendezvous key) built and checked here, carried as an AX.25 UI frame for `firmware/packet`'s 1200 baud AFSK without changing its format; when to send (at key-up, then every 5 s, one dwell off the pattern). Receive: a burst with a bad tag is ignored; sync lost, hop on the own clock for Hop hold (default 30 s, 5-300), then park on the rendezvous channel with "no sync" until a burst. HOP_STATE's time source and synced fields come from here: wire them if `hop.c` has a place, else say so in Next.
3. **TIME_SET** in `firmware/oproto/`: id 0xA6, control (refused without control, like the other control messages), UTC ms u64 and round trip ms u16, under capability bit 20 (no new bit). Additive. Encode and decode test; `web/oproto.js` encodes it, with a `web/test/` case; `docs/protocol.md` in the same words as the others. Who handles it on the radio is the fork glue's job later: say so in Next.

Test 8 (`firmware/test/test_hopsync.c`): a pulse with jitter, clocks drifting 50 ppm, bursts and late joining, the hold, then parking, a burst with a bad tag ignored, TIME_SET with a round trip; and two instances with one key land on the same channel each slot after syncing by each source. Test 10 (the stock order) stays last (`STATUS.md` Waiting on me 22, default); no on-air tests.

## Leave alone

The fork, `firmware/crypt/` (read only), `firmware/packet/`'s formats, `firmware/txpolicy/`, `firmware/txprotect/`, the flash, the serial EEPROM, `tools/swd/`. `hop.c`'s pattern and TX check stay as they are (add, don't change; its tests keep passing). No device, no USB serial port. Another job, crypt-data, works in `firmware/cryptdata/`, `firmware/oproto/` (CRYPT_STATE 0xA5), `web/oproto.js` and `docs/protocol.md`: add your lines beside the others' so a merge keeps both (in `oproto.h` put 0xA6 on its own line after `OP_HOP_STATE`'s line), and in `firmware/Makefile` add your block after the hop block. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/hs-*`.

## Checks

The build lock is held by the coordinator's merge check: run no build that takes it, no `make check test`, no panelsim. By-name host tests only (`test_hopsync`, `test_hop`, `test_oproto`, any you touch, through `make -s -C firmware run-<name>` or the test's own target) and `node --test web/test/`, each in the foreground with a `timeout` above its length. Commit and push after each item (`git push -q -u origin hop-sync` the first time).

## Report

`docs/reports/hop-sync.md`, at most 25 lines: the clock and its sources, the guard per rate, the burst's bytes and air time, the hold and parking, TIME_SET's fields, tests by name with counts, commits, Next (the fork glue: the pulse on PB5 if GPS is fitted, the burst on air, TIME_SET's handler and the web app sending it after HELLO, HOP_STATE's sender; the stock order once the owner answers 22). Branch pushed. Hand back at most 4 lines.
