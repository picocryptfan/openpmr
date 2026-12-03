# hop-core report (hop-crypt job 3)

Branch `hop-core`, from master 44226fb. 3 Dec 2026. The fork and `firmware/crypt/` untouched.

1. **`firmware/hop/`** (ee0dab0), C11, no allocation. Hop key = `crypt_subkey(master, CRYPT_SUB_HOP)`, kept in `hop_t` and wiped by `hop_end` (as is the cycle's order); keystream buffers wiped after each shuffle. Cycle c: ChaCha20 under the hop key, nonce = 4 zero bytes then c as u64 little-endian, counter from 0; Fisher-Yates from the top, each draw a little-endian u32 rejected at or above the largest multiple of the range. Slot = whole dwells since 2026-01-01 00:00 UTC (`HOP_EPOCH_MS`); dwell = 1000 / rate ms.
2. **TX per hop** (ee0dab0): `hop_tx_dwell` asks a check for the slot's frequency: `hop_txp_check` builds the selection from `rfp_target` as `test_txpath` does and calls `txp_check_tx` (TX lock, all three TX ranges, region, the filter and PA rows), unchanged. A refusal sends nothing that dwell and counts in `refused`; a txprotect trip, unkey or PA off ends the over until the next `hop_over_start`.
3. **HOP_STATE** (d01b0dd, docs e1086b7): 0xA4, cap bit 20, 18 bytes: u8 on, u8 rate, u16 N, u8 time source (0 none, 1 GPS, 2 app, 3 burst), u8 synced, u64 slot, u32 refused hops; decode refuses on/synced over 1, time over 3, rate over 50, N over 1000. `test_oproto`: 0 failed (vectors 80 good, 62 bad), 11 new checks.
4. **Tests 6 and 7** (ee0dab0): `test_hop` 77 checks, 0 failed, on a fixed 32-byte master (no PBKDF2). Two instances agree over 1 000 000 slots (100 channels); each channel once in each of 10 000 cycles; a master differing in one bit differs on more than 95 % of 100 000 slots; a set across 30 MHz, 64 MHz and (FM) 17 MHz refused; a stub refusing one channel skips exactly its dwell (99 sent, 1 refused); a real txprotect SWR trip (5.0 against threshold 3) ends the over.

API: `hop_settings_default/validate`, `hop_slot`, `hop_dwell_ms`, `hop_cell_of`, `hop_set_build` (range, or memory frequencies the caller supplies), `hop_begin/end`, `hop_index`, `hop_hz`, `hop_over_start`, `hop_tx_dwell`, `hop_txp_check`, `hop_err_text`.

Chi-square on which channel holds position 0 of each cycle (100 channels, 10 000 cycles, 99 degrees of freedom): 117.9; position 50: 106.4; threshold 148.23 (p = 0.001).

Filter-edge rule as built: every channel must give the same `rfp_target` low-pass setting, band-pass entry and expander-7 pattern (tables keyed by variant A, model id B and region), the same `rfp_exp4_rx` mask and value (expander-4 range, keyed by A and model range), the same side of the receive IF edge and, in FM, of the FM TX edge (a small table in hop.c keyed by model id, one row 0-7: 64 and 17 MHz from the design). Otherwise "Crosses a filter edge", never split; an unknown variant is refused.

Design gaps and what I chose:
- N: the brief says at most 1000, the design 1024 for a range; built 1000 for both.
- A set needs at least 2 channels (unsaid).
- "Checked when set inside the TX range setting": done with `txp_check` and TX lock left out, so a locked radio can still receive on a hop set; TX lock is enforced per dwell.
- `rfp_target` flags passed as 0 (the stock's run-time override conditions are not traced).
- Message ids: HOP_STATE takes 0xA4 and bit 20 by the design's order (KEY_LIST 0xA0 to TIME_SET 0xA5; crypt 19, hop 20, sealed 21); `OPROTO_MINOR` left at 2, as JS8 sending left it.
- Memories: hop can't read the store, so the caller passes the memories' frequencies; an empty one refuses the set.
- Stock order: memories in order from slot 0; the GPS-pulse restart is not built.

Full check (`make -s -C firmware check test`): not run. The merge-check lock stayed busy past the 590 s wait, so per the brief it was not retried. On d01b0dd/e1086b7 by name: `test_hop` 77 checks 0 failed, `test_oproto` 0 failed, `test_txpolicy` "all firmware/txpolicy self-tests passed".

Next: run the full check on the merge result. Then the menu rows and the fork glue (a later job); rendezvous channel and sync burst; the time base (TIME_SET, GPS pulse).
