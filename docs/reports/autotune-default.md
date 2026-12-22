# autotune-default: "Auto tune at SWR" on by default at 2.0

Brief: `autotune-default` (17 Dec 2026). The owner said yes (17 Dec 2026, about 21:50 UTC). Branch `autotune-default`.

## What changed
- Setting 567 (EEPROM_PMR171_TUNER_AUTO, "Auto tune at SWR"): the default is now 20 (SWR 2.0) instead of 14 (off). The stored value is SWR x10; 14 is still "off" and the range 14-80 is unchanged.
- The default lives in two places, both changed: `pmr171_tuner_glue.c` (the variable's start value) and `ui_configuration.c` (the store's default). A new `PMR171_TUNER_AUTO_DEFAULT 20u` in `pmr171_tuner_glue.h` feeds both. Comments in the glue header and `ui_configuration.h` updated.
- Help text in `firmware/settings/settings.c`: "2.0 by default. The tuner tunes when the SWR goes above this, once it is on. Off: never."
- CHANGELOG line under "Transmit and protection".

## Not changed, on purpose
- "Antenna tuner" (566) stays off by default. Auto tune acts only once the tuner is on, so nothing tunes until a user turns the tuner on.
- The tuner library's own default (`TUN_AUTO_OFF`, `firmware/tuner/tuner.c`, checked by `test_tuner.c` "defaults") stays: the glue overwrites `auto_x100` from the setting (`pmr171_tuner_glue.c:178`), so the library default is not what the radio uses.
- Searched for other places that state the default: `tools/settings-rows-check.py` (names the row only), `tools/panelsim` (lists the row, holds no default), `firmware/test/test_settings.c` (range 14-80 only), `development/hidden-settings.md` (the row is not hidden). None needed a change. Older reports (`docs/reports/tuner-plan.md`, `settings-g89.md`) and `docs/status-archive.md` record the earlier "off by default" as history and are left alone. No manual text names it.

## A radio that already holds a value for 567
`UiReadSettingEEPROM_UInt8` (`ui_configuration.c`) keeps a stored value that is in range 14-80, so such a radio keeps it (a saved "off" stays off). Only a radio with no stored 567, or one out of range, or after a reset to defaults, gets 2.0. No migration added.

## Checks
- `tools/build-uhsdr.sh firmware-pmr171`: exit 0.
- `make -C firmware check` part ran in the first `check test` run: settings-rows-check 0 failing, the other checks ok (that run was cut off by my own timeout in the test part).
- The full `test` target was started again and stopped by me: it sat in `test_flash_store` (unrelated) for over 10 minutes on the shared machine; it had passed `test_fwwriter`, `test_ft2` and earlier with 0 failures. Not a full run.
- The tests the change touches, built and run on commit 4fdd9351 (code unchanged since the first commit): test_settings 6433141 checks, 0 failed; test_tuner 942 checks, 0 failed; test_menuwalk ok; test_tune ok; test_uiapps 67780 checks, 0 failed.
- No test sets the default of 567 (they check the range 14-80); none was added: the default is in `ui_configuration.c`, which no host test builds.
- Not run: the full host suite (merge-check queue), the radio.

## Fix round (review of #135)
- 6d65cf34: `tun_auto_want` now takes the reading's forward power and wants a tune only at `TUN_MIN_CALC_W` (0.25 W) or more. Under it, `tun_swr_x100` gives its "infinite" value and the review's probe saw that start a tune in an SSB pause. A reading under the floor returns no tune and leaves the band's once-per-band mark alone; the glue's `auto_pend` is only ever set by a true answer, so a low reading never clears a pending want. The glue passes `rd_fwd`.
- New checks in test_tuner (setting 2.0): 0.10 W gives no tune; 10 W at SWR 1.22 gives none; 10 W at SWR 3.0 then gives a tune on the same band. With the floor taken out (the line replaced by `(void)fwd_w;`), two of them failed: "0.10 W: no tune" and "10 W at SWR 3.0", the second because the low reading had used up the band.
- 076ffa37: 567's help now reads "Once the tuner is on and tunes are allowed, it tunes when the SWR goes above this" (110 bytes, limit 120), and the CHANGELOG line says tunes are held off for now, until the tuner's relays are tested.
- Other triggers checked for the same fault, none found: in tuner.c, the tune's own readings (an unread step counts as rho 2.0 and ends as "No forward power" through `got_reading`), the bypass and accept limits (`byp_swr`, `best_swr`: infinite is never within a limit), `match_usable` (stored values only) and `tun_swr_trip_held` (no reading). In the glue, `last_swr` is shown only, and the other `tun_swr_x100` call is in the tune's own path. The SWR trip outside the tuner (txprotect, meters) was not part of this check.
- Not known: whether the first reading after a key-up, at 0.25 W or more, can read high while power ramps; the review marked it plausible, not checked. Only a radio run with the relay build flag (#113/#133) would settle it.
- Checks on 076ffa37 (tests run on that tree before its commit, the build after): test_tuner 945 checks, 0 failed; test_settings 6433141 checks, 0 failed; `tools/build-uhsdr.sh firmware-pmr171` finished with no error lines, its PMR-171 file checks 0 failing. The glue's auto path builds in it; it is live only with the relay flag, which this build lacks. Not run: the full host suite, the radio.

## Off by default (Aram's review of #135)

Aram's review (18 Dec 2026, 04:28 UTC, changes requested) asked that "Auto tune at SWR" stay off by default for now; the owner agreed. So "What changed" above no longer holds: 567's default is off (14) again, and this pull request now brings only the reading floor (00493d97) and the help, comment and changelog text.
- Merge of `origin/master`: cceff639, 41 commits, no conflicts.
- b3aba097: `PMR171_TUNER_AUTO_DEFAULT` is now `PMR171_TUNER_AUTO_OFF` (14), so the start value (`pmr171_tuner_glue.c`) and the store's default (`ui_configuration.c`) are both off. The comments in `pmr171_tuner_glue.h` and `ui_configuration.h`, 567's help (`settings.c`) and the CHANGELOG line say so; the CHANGELOG line now describes the 0.25 W floor. The range (off, 1.5 to 8.0) is unchanged.
- No settings migration or first-boot value exists for 567 apart from the store's default, found by a search for `TUNER_AUTO` and "Auto tune at SWR". A radio that already holds a value keeps it.
- New check in test_settings (test_settings.c:467): the store's line uses `PMR171_TUNER_AUTO_DEFAULT`, the glue defines it as `PMR171_TUNER_AUTO_OFF` (14), and the start value uses it. With the branch's earlier `pmr171_tuner_glue.h` (default 20) it fails: 1 failed. The library default (test_tuner "defaults") was off all along.

Not done, Aram's conditions for ever turning auto tune on by default:
1. No auto tune after a transmission from CAT, the app, a digital mode or the beacon.
2. A message on every link.
3. The correct power text.
Also from that review, not done here: the 0.25 W floor applies to the scaled reading, so a Power meter scale of 500 % or more lets readings from 0.05 W through; #107 fixes this by passing the stock's own pair.

Checks on b3aba097: test_settings 6433143 checks, 0 failed; test_tuner 945, 0 failed; firmware-pmr171: not run. `tools/build-uhsdr.sh` waited on a merge check running in another worktree (store-asks) from 01:39 UTC, and I stopped it at 01:46 UTC rather than leave it on the build lock (a first stop at 01:45 hit only its wrapper); the build is owed, and #135's own merge check builds it. Not run: the full host suite (merge-check queue).
