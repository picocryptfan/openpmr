# vox-fixes: VOX lockout, default threshold 10, the receive-only glue test

Brief `docs/briefs/vox-fixes.md`; review items 1, 2 and 6 of `docs/reports/image-review.md` (branch `image-review`). Written by the vox-fixes job, 30 Nov 2026.

## Items

1. **Lockout** (fork `f591af70`, here `e9b6c28`). After a failed key-up (refused, a trip, the TX timer, or TX ended by anything but VOX's own release) `vox_tick` locks, and only a tick with VOX_EN off clears it (`firmware/vox/vox.c`); the level falling no longer does. New `vox_locked()` and `Pmr171Vox_Locked()`. Screen: the menu's SET › VOX_EN value reads `LOCKED` while on and locked (`ui_menu.c`, `CONFIG_PMR171_VOX_EN`); its help text says so. It shows when the menu item is drawn; no status line was added. Tests: `test_vox` rows `stuck` (gaps of 1, 100 and 1000 ticks as silence and as a stopped stream, loud audio between) and `off_on` for a refused key-up, a trip and a stuck source keyed 30 s into the TOT; 11 checks fail on the old core. `test_vox_glue`: the TOT row fails on the old glue. The old row "after the level fell: may key again" asserted the behaviour the brief removes; it is now the `stuck`/`off_on` pair.
2. **Default threshold 10** (same commits). `VOX_THRESHOLD_DEFAULT` 50 -> 10, which id 507's table line and the menu take; no other id or default moved. Comments, the menu help, `ui_configuration.h`'s 507 comment and `docs/stock-firmware.md:110` say 10. `test_vox_glue` checks the default, no key at -24 dBFS peak (reads 6), a key at -18 dBFS (reads 12); it failed on the old default.
3. **Receive-only test** (`e9b6c28`). `test_vox_glue` includes the fork's glue whole, as `test_txp_glue` does, over `test/voxglue_stub/`, built twice: as is and with `-DPMR171_RX_ONLY` (`test_vox_glue_rx`). The TX request stub does what `RadioManagement_Request_TxOn` does in each build (RX-only: refuses, no request, `radio_management.c:1562`); a stub, so the test shows the glue never keys when that entry refuses, and asks once per off/on, not every tick. Both builds also check TX lock (the glue asks nothing, VOX locks).

## Notes

- Toggling VOX off and on through the link within one 10 ms tick could miss the off; the panel can't. A counter of writes would close it; not done.
- An operator's own TX off during a VOX key-up also locks VOX (TX ended not by VOX): shown as LOCKED, off and on to re-arm.
- Option not taken: a `-DPMR171_RX_ONLY` guard in the glue itself, so VOX never asks.

## Checks (on e9b6c28 here, fork f591af70)

- `make -C firmware check test`: exit 0, no FAIL, `test_vox`, `test_vox_glue` and `test_vox_glue_rx` ok. `make -C firmware hamlib`: exit 0. `tools/panelsim/check.py`: 0 warnings, 5/5 scenes pass.
- `tools/build-uhsdr.sh` `firmware-pmr171`, `-rx`, `-negtest`, one after the other: rc 0, warnings 37 each (no new one); layout, EEPROM and pin checks ok, saicheck 15/15, the negative tests ok.

## Device run (owner at the radio, with their OK for each key-up)

1. Owner's PC program at its usual digital-mode level, VOX on, threshold 10: keys; lower the PC level until it doesn't, note the reading.
2. TX timer set short; a stuck tone from the PC keys past it: TX ends, VOX_EN shows LOCKED, stays off through a pause in the tone; VOX off and on keys again.

## Next

Done; the coordinator merges `vox-fixes` (fork first) and reads the diff against review items 1, 2 and 6.
