# fm-fixes: FM and Bluetooth MUSIC take one audio route at a time, the FM hold has an owner

Brief `docs/briefs/fm-fixes.md`, from `docs/reports/fm-review.md` § Findings. Branch `fm-fixes` here and in the fork.

## Items

- **F1, one audio route at a time** (here `5270916`, fork `eaffddfe`). `fmchip_share_*` in `firmware/fmchip/` is the one owner of exp 0 bit 14: opening FM or MUSIC first closes the other, and the open waits (pending, opened by `Pmr171Fm_Poll`) until that close has put its lines back. A close that can't finish (bus error) is owed and retried by the poll, also after its pending open was dropped. FM's line save and restore moved from the glue into `fmchip_route_open`/`fmchip_route_close`, so FM saves its levels only after MUSIC is out: it restores the receiver's route. `bt_music` now returns -1 when a route-out write fails, so the owner retries it. `Pmr171Bt_Music` goes through the owner (0 done, 1 waiting, -1 refused).
  - What a user sees: opening MUSIC with FM on turns FM off and the FM menu's on/off line reads "BT MUSIC"; opening FM with MUSIC on routes the audio to FM and the phone is told to pause (the module's stop command), which is the only notice until a MUSIC screen exists.
  - Host tests (`test_fmchip` `test_share`): FM over MUSIC and MUSIC over FM, each closed in both orders; MUSIC waiting for FM's close while exp 0 doesn't answer, and FM waiting for MUSIC's; a close during the other's pending close, both ways. Each ends with exp 0 at the receiver's levels (bit 14 high, bits 8 and 10 low, also on the simulated chip), exp 5 at start-up and the hold off. These are new functions, so they don't build on the base commit.
- **N1, the hold has an owner** (`5270916`). While the hold is on, `expander_set` refuses any move of exp 5 bits 9 and 13 (`EXP_REFUSED_TX`, counted in `fm_refused`); only `expander_fm_set`, which `fmchip_route_*` uses, moves them. Tests: `test_expander_hold` (changed: its owner moves now use `expander_fm_set`, and the plain calls are checked refused and counted) and `test_share` (another writer during the hold, then the close releases it).
- **N2, power-off retried** (`5270916`, fork `eaffddfe`). `fmchip_stop` leaves the chip in a new `FMCHIP_STOPPING` state when 02h = 0 fails; each tick retries, the state is off only once written, and the 20th failure in a row gives up (FAULT, then nothing sent). The fork's poll ticks the chip while it is stopping, also after FM has closed. Test: `test_stop_retried` (failing bus, then recovery; and 20 failures).
- **N3, doc** (`7a42c95`): `docs/reports/store-grow.md` line 11 now names the IWDG the fault path starts and the 32 s stretch at the next boot; the transfer time stays an estimate.

## Warnings and limits

- If an expander on the MUSIC route never started (exp 0 or 2), MUSIC's close can't finish and an FM open stays pending; FM's own lines are on exp 0 too, so FM would not work there either.
- A pending FM open shows OFF in the menu until the next poll opens it.

## Checks (here `5270916`, fork `eaffddfe`; later commits here are docs only)

- `make -C firmware check test`: exit 0, all suites passed (`test_fmchip` 0 failures, `test_btmod` 0 failed, `test_expander` all pass).
- `make -C firmware hamlib`: 33 passed, 0 failed (6 answers differ from the radio, as the tool prints).
- Web tests: 31 of 31 pass.
- `tools/build-uhsdr.sh`: `firmware-pmr171` rc 0, warnings 37; `firmware-pmr171-rx` rc 0, warnings 37; `firmware-pmr171-negtest` rc 0, warnings 37. Layout, EEPROM and pin checks ok on the first two; saicheck pass.

## Device run would confirm

1. FM open: broadcast audio; then MUSIC open: FM menu reads "BT MUSIC", phone audio plays.
2. FM open again: the phone pauses, broadcast audio plays; FM close: the receiver's audio.
3. MUSIC open then close: the receiver's audio. Read back exp 0 after each close: bit 14 high, bits 8 and 10 low.

## Next

Review of this branch, then the device run above.
