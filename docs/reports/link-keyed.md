# link-keyed: why no TX_STATE or STATE went out on the link while keyed

Brief `docs/briefs/link-keyed.md`. Branch `link-keyed` from `origin/master` 0e8df4c5. No radio, no TX.

## Finding
- The 15 Dec cause is not known. The code alone doesn't settle it, and no radio run was allowed in this job.
- The poll is not skipped in TX. `UiDriver_TaskHandler_MainTasks` calls `CatDriver_HandleProtocol` every pass (`ui_driver.c:8209`), and `Pmr171Cat_ServiceMid` calls it twice more (`:8369`, `:8379`). Each call runs `cat_usb_service`, then `Pmr171Oproto_Poll` (`pmr171_cat_glue.c:1068`), then `streams_poll` for both ports (`pmr171_oproto_glue.c`, the loop over `OP_PORTS`). None of these is gated on `ts.txrx_mode`. The USB interrupt isn't turned off in TX, and the "connected" test is USB enumeration only (`pmr171_cat_glue.c:97-100`).
- What blocks STATE and TX_STATE together is a lack of room: each needs `stream_fits` (port room >= frame + `OP_RESERVE` 256). The CDC ring holds 2048 bytes, minus one 64-byte packet (`usbd_cdc_if.c:85`, `:348-354`). It drains only while the host reads, at SOF (`:492-505`). A host that stops reading fills it, and after that nothing goes. That is the one cause in the code that would explain both being missing. Whether it happened on 15 Dec: not known.
- The client side is not known either. `pmr171/pmr171/oproto.py` has no TX_STATE (0x34) in `T`, and `decode_payload` raises `OprotoError(UNKNOWN_TYPE)` on it (`oproto.py:426-429`). A script built on the library that decodes every frame would fail on the first TX_STATE. `fwupdate.py:161` is the one library caller. Which client watched on 15 Dec, and whether it took STATE (stream 1) and METERS (stream 2): not recorded.
- Defect found and fixed: TX_STATE's 200 ms timer was one `static` shared by both ports (`streams_poll`, before this fix). With USB and Bluetooth both taking METERS, the port polled first reset the timer, and the second port's check in the same pass found 0 ms gone. So the second port never got TX_STATE while keyed. STATE was not affected (its time is per port).

## Fix
- ede6ecc5 `pmr171_oproto_glue.c`: `tx_state_ms` moves into `struct op_port`, so each port gets its own 5 Hz. It is one field plus two uses. Nothing in the TX path, the protections or the txtick guard changes, and no frame or size changes.
- Test: none fails before this fix. No host harness compiles `streams_poll` (searched `firmware/Makefile`, `firmware/test`, `tools/panelsim`). The brief's full-buffer host test is not done (see Next).

## Checks
- On ede6ecc5 (the fix; b628d06d adds only this report): `tools/build-uhsdr.sh firmware-pmr171` rc=0, 36 warnings, 0 errors (whether 36 is the base's count: not checked). `tools/txtick` 45 passed. `make -s -C firmware check test` (it builds the glue tests that include this file): NOT complete. My `timeout 280` cut it off (exit 124) while the build's checks ran beside it; no FAIL in its log up to then. It must be run again. The build's later checks overlapped the host tests by mistake (two runs at once in one worktree).
- Not run: the app protocol tests and web tests (no protocol change), panelsim (no new call).

## Next
- First: `tools/capped.sh make -s -C firmware check test` on 3e115095 or later, alone, with a longer timeout.
- A host harness for `streams_poll` (`firmware/test/test_streams_glue.c`, stubs for `ts`, `swrm`, `CDC_Tx_Free`, `Pmr171Bt_TxFree`). With it: a test that fills the ring and checks STATE and TX_STATE go once room returns, and a two-port test that fails on the old shared timer.
- Row 2 (tx-plan §2), with the owner there: during a key-up, read over SWD each port's `sub[]` rates, `hello`, and `CDC_Tx_PtrIn`/`CDC_Tx_PtrOut`/`CDC_Tx_State`, and record which client is reading. That settles full buffer against no subscription against the client.
- The host library: add TX_STATE (0x34, 24 bytes, `oproto.h:246`) to `T` and `decode_payload` (a protocol change for the app tests).

## Part 2 (brief `docs/briefs/link-keyed-2.md`)
- Host tests on b34694f3: not run. The run waited 9 min on the build lock (another job held it), so I stopped it before `make` began (group gone, checked) and ran them once on cacf233b instead (Checks).
- cacf233b `firmware/test/test_streams_glue.c` (Makefile target `build/test_streams_glue`, in `test`): `streams_poll` with `due`, `send_state`, `stream_fits`, `port_room` and `cdc_room` taken out of the glue, and `CDC_Tx_Free` out of `usbd_cdc_if.c`, as the link keys test does. Each frame sent advances the modelled ring by its size; the test counts any frame that would overrun it.
  - Full ring: STATE 5 Hz, METERS 10 Hz, keyed, the state changing every 100 ms, the host not reading for 30 s. The ring fills to under 288 free bytes, is never overrun, and for the last 2 s no STATE, TX_STATE or METERS goes. Once the host reads, one STATE goes with the latest state and TX_STATE resumes at 5 Hz.
  - Two ports (USB METERS 10 Hz, Bluetooth 2 Hz), keyed 1 s: TX_STATE USB 5, Bluetooth 5; none in receive, METERS goes on. On ede6ecc5's parent (the shared timer) it fails: Bluetooth 0 (`FAIL test_streams_glue.c:170`).
  - The ring fills before 2048 bytes are queued: streams stop once free room is under frame + 256 (`OP_RESERVE`), which leaves the reserve for replies. That is the code's design, and the test checks it as it is.
- cacf233b `pmr171/pmr171/oproto.py`: TX_STATE (0x34) in `T` and the decode table (24 bytes, as `oproto.c`). New `test_tx_state_decodes` (fails before: `decode_payload` raised UNKNOWN_TYPE) and a `tx_state` vector in `firmware/oproto/vectors.json` (the C and web tests read it). The web app's decoder has had TX_STATE (`web/oproto.js:178`); `web/` is unchanged.

### Checks (part 2)
- `make -s -C firmware check test`: NOT complete on any part-2 commit. Two runs waited on the build lock (9 and 10 min; another job held it) and I stopped both before `make` began (groups gone, checked). A third run, on the final commit, was started at hand-back: log `build/link-keyed-2-tests3.log`. Its result is not known.
- `build/test_streams_glue` alone (one compile, outside the lock): all passed on cacf233b; on ede6ecc5's parent glue, 1 FAILED (above).
- `python3 -m pytest -q` (pmr171) on cacf233b: 126 passed.
- `node --test web/test/`: on cacf233b 301 of 302, the fail was `every good vector both ways` (it counts 124 vectors; now 125). d4e8c4c6 sets the count to 125: 302 passed. The test itself is unchanged otherwise, and now checks the TX_STATE vector both ways in the web decoder.
- Merge line (carry-tx-e, 22 Dec 2026, batch terms, merge commits): base 3155ab50 (8de7b807), then the approved heads of #169 d506f17f, #264 dbee61a9, #73 db85d7dc, #260 3e5d3c11, #214 6b2521f6. Conflicts: the Makefile `test:` line each time (both sides' targets kept, `$(STRG_T)` after `$(LKG_T)`) and the web vector count (131 good, 12 raw: the base's 130 plus TX_STATE). Merges clean on the chain (batches 2-3, 260 277 208 214 66). On d2962d91: test_oproto 0 failed, test_streams_glue all passed, web 350 of 350, pytest test_oproto 24 passed.
- Not run: `tools/build-uhsdr.sh`, txtick (no code under `uhsdr/` changed). No radio runs (brief).

### Next
- Read `build/link-keyed-2-tests3.log` (or run `make -s -C firmware check test` on this branch's head): the firmware host tests are the one check left.
- Row 2 (tx-plan §2) at the radio, with the owner there, to settle what happened on 15 Dec.
