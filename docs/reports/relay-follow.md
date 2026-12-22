# relay-follow: Aram's follow-ups on #255

Branch `relay-follow`, stacked on `relay-rest` at 17f0ee1f (#255's head). Brief: `relay-follow` (22 Dec 2026). No radio. Written 2026-12-22 03:3x UTC.

## Done

| # | Item | Commit | Test |
|---|------|--------|------|
| 1 | The key-up strobe on row 5 comes from the relay wiring row in use (`key_strobe`, new last field of `exp_relay_wiring_t`; the PMR-171 row gives bit 14), not the fixed `expander_key_bits` table, which is gone. Before a row is given, or with no row, `expander_key_set` refuses every row 5 bit. | 75eccde4 | `test_expander` `test_key_strobe` (doesn't build on 17f0ee1f: no `key_strobe`) |
| 2 | Review follow-up 1: after a start-up NACK, the tuner tick (`rly_step`) and the key-up check (`Pmr171Tuner_KeyGate`) call `expander_relay_restart` while rows 5 and 6 haven't started (new `expander_relay_rows`), with the bus free. V/UHF TX no longer waits on an HF key-up's retry round. | f327e598 | `test_keygate_glue` "V/UHF, rows not started: started again, keys"; built against 17f0ee1f's glue it fails to build (its restart stubs go unused: the old key-up check never calls a restart); `test_expander` checks `expander_relay_rows` |
| 3 | Review follow-up 2: a comment at the V/UHF GO in `Pmr171Tuner_KeyGate` and at `expander_key_set` saying the V/UHF step 4 latch still runs while a rest is due, and why no coil moves (group-0 codes 4-7 carry no coil, as the #255 review says of #227's map). Comment only. | 061bc066 | none (no behaviour change) |
| 4 | Review follow-up 3: `rly_probe` now reads rows 5 and 6 back against the shadow (`expander_relay_check`, output pins only). A row that differs is marked not started, so the next restart writes it again; the retry round runs only when both match. | 43ba5632 | `test_expander` `test_relay_check`: a chip reset to all inputs is caught, then restarted (doesn't build on 17f0ee1f) |
| 5 | Review follow-up 4: `latch()` is guarded, not removed. Nothing in the firmware reaches it (nothing emits `TXSW_OP_TUNER`), but panelsim's `rlystrobeglue` scene calls `Pmr171Tuner_SourceCode` in its relays-on build. It now refuses unless both rows have started with no rest due, and a NACKed strobe write marks row 5's rest due (the shadow holds the rest, which the tick writes again). | c68f40f2 | none: no host test reaches `latch()`; panelsim's relays-on scenes would, not run here |

## Test changed
- `test_expander` `test_relay_rest_row`: its made-up row `one` (strobes on bit 10 only) now gives `key_strobe` bit 14, the bit the old table gave every row, so its `expander_key_set` steps on bit 14 test what they tested before. No assertion changed.

## Tests on c68f40f2
23 test binaries built and run, 0 failing: test_expander, test_tuner, test_keygate_glue, test_txrefuse_glue, test_tune_glue, and every test that links `expander.c` (test_txpath, test_fmchip, test_fmapp, test_rfpath, test_eepromcal, test_txcarrier, test_exp4, test_tune, test_board, test_rfp_startup, test_bandfollow, test_pwrtab, test_txprotect, test_txsweep, test_hop, test_hopsync, test_hoprun, test_txp_glue). No full host suite.

## Not run (for the build queue)
- The firmware build (`tools/build-uhsdr.sh firmware-pmr171`): the tuner glue and the expander changed.
- panelsim, both builds: `tools/panelsim/main/stubs.c` gained `expander_relay_rows` and `expander_relay_check` stubs, and `sim_wiring` a key strobe. In the relays-on build the tick now calls the stubbed restart while the sim's rows 5 and 6 haven't started, which may change scenes that expect them not started; not known until it runs.

## Open points
- The restart from the tick runs every 10 ms tick while rows 5 and 6 stay silent (one NACKed write each), as the rest write already does. No back-off.
- The read-back assumes these chips' input register reads the level each output pin drives. Not checked on the radio: a read of rows 5 and 6 at rest (input register 0) against outputs 0x4400 and 0x5AB4 would settle it. If it doesn't hold, every HF retry round is refused (the safe direction).
- After a start-up NACK, `rfp_relay_startup` also marks row 5 failed and identifies the board again. Whether the board then stays known, so that V/UHF TX is allowed at all, wasn't checked by this job.
- Review follow-up 5, for the record: the bypass retry backs off from 1 s to 60 s and runs only on a refused key-up, so after a long fault recovery can take PTT presses up to a minute apart. No code change.
- `txswitch.c`'s own row still names `strobe_bit = 14`; it is that file's model-keyed row, and now must match the wiring row's `key_strobe` or the key-up's write is refused.

## Round 2: Aram's review of #283 at c52f81a4
- High, dd98f9c1: `rfp_relay_apply` (rfp_relays.c) runs `rfp_board_apply`, then, when the board is known, sets its row's `strobes` and `key_strobe` through the new `expander_relay_use` (nothing written); `Pmr171Expander_ApplyAnswer` calls it. Startup and pulse use the same helper. Test: `test_late_answer` (test_expander), each answer, relays off (no pulse: the key strobe low and high acknowledged) and on (after a pulse). It cannot build on c52f81a4 (`rfp_relay_apply` is new); its `rfp_board_apply`-alone line checks c52f81a4's path still refuses the strobe.
- Medium 1, dd98f9c1: `expander_relay_check` also reads the config and polarity registers against the start-up's. Test: a reset chip whose floating inputs read the shadow (`test_relay_check`).
- Medium 2, dd98f9c1: `check_bad` counts mismatches in a row; after `EXP_CHECK_REWRITES` (3) the rows are no longer marked for rewrite, `expander_relay_mismatch` is 1 until the next start-up, and the HF key gate returns `PMR171_TUNER_PINS`, shown as "TX off: relay pins mismatch" (TXR_TUNER_PINS, wire 65 since #251 merged in; 64 before). V/UHF keys as before. Tests: test_relay_check, test_keygate_glue, test_txrefuse.
- Low 1, dd98f9c1: `rly_step` restarts rows only when `allowed` (never keyed); `expander_relay_restart` writes row 6 only once row 5 is up. Test: test_relay_check.
- Low 2, dd98f9c1: the `KeyGate` restart only with a relay wiring row. Test: test_keygate_glue.
- Low 3, dd98f9c1: test_key_strobe checks the PMR-171 row's key strobe is one bit and group 0's strobe. Not done: tying txswitch.c's `strobe_bit = 14` to it at compile time (txswitch doesn't include expander.h); left open.
- Low 4: no change (the safe direction, as the review says).
- 3352dcbc: panelsim's stubs gained `expander_relay_mismatch` (0). Not built or run here.
- Defaults chosen: 3 rewrites before the back-off; recovery from the back-off only at the next start-up (power cycle).

## Tests on dd98f9c1
27 test binaries built and run, 0 failing: test_expander, test_tuner, test_keygate_glue, test_txrefuse_glue, test_tune_glue, test_txrefuse, test_pttwait, test_rfpath, test_board, test_rfp_startup, test_exp4, test_txpath, test_fmchip, test_fmapp, test_eepromcal, test_txcarrier, test_tune, test_bandfollow, test_pwrtab, test_txprotect, test_txsweep, test_txchain, test_hop, test_hopsync, test_hoprun, test_txp_glue, test_acall_glue.

## Not run (for the build queue)
- The firmware build (`tools/build-uhsdr.sh firmware-pmr171`) and panelsim, both builds, on 3352dcbc.
- On a radio: reading rows 5 and 6 at rest (Aram's medium 2 hardware question) is still open.

## Batch merge: #251 (22 Dec 2026)

- Merged #251's approved head 9032e26b (`chan-txoff`) in 42b6fe017, as Aram's batch terms ask: #251 goes first and both gave `txrefuse.c/.h` their code 64. #251 keeps 64 (TXR_CHAN_TX_OFF); TXR_TUNER_PINS moves to 65, after it in the enum, in test_txrefuse and in `docs/protocol.md`'s table.
- On 42b6fe017: test_txrefuse, test_txprotect, test_expander (relay check), test_pttwait, test_tune_glue, test_txmove ok; test_keygate_glue 28 checks, test_txrefuse_glue 47, test_swrsweep 306, test_txchain 117 pairs: 0 failed.

## Next
Coordinator: the firmware build and panelsim on 3352dcbc, then Aram's re-review of #283.
