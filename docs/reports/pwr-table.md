# pwr-table: the per-unit power table (16 Dec 2026)

Brief: `docs/briefs/pwr-table.md`. Design: `docs/reports/power-watts.md` §1 and §5 job 5 (branch `power-watts`), with the owner's answers to Q1-Q3.

## Done
- `firmware/pwrtab/` (pwrtab.h, pwrtab.c) and `firmware/test/test_pwrtab.c`, in `make test`: 7ec16960.
  - A model table keyed by model id and board variant: the PMR-171 row (any variant) holds the drive rows' ids (`eepromcal_hfp_row_ids`), store ids from 880, step 1-25, the set figure 1-50 W, points used from 2 W, the top rule's 7.2 %. No watts in the repository.
  - Store: 14 slots with a row x 6 points = ids 880-963. One u16 per point: step in bits 15-11, 0.1 W in bits 10-0; 0, 0xFFFF and step 0 are an empty point.
  - `pwrtab_drive`: the step interpolated on the root of P between the two points either side, the factor interpolated between the whole steps' `eepromcal_hfp_factor` (variant 2's row rule and variant 3's B rule both tested). Below the lowest usable point the step scales with the root of P from it, never under step 1.
  - The top by the 0.3 dB rule; a table not rising up to its top, or two points at one step, is refused (PWRTAB_FALLING, no drive); points past the top are not checked and not used (fix round).
  - Q1: PWRTAB_MAX with the top's step and watts. Q2: PWRTAB_UNMEASURED, the user's step (held to the range), `measured` 0. Q3: `peak_dw` and `carrier_dw`; SSB no carrier, AM's carrier a quarter of the peak, read from the table at the carrier.
- Mutation check: 18 edits, each taking one rule out of pwrtab.c (root-of-P interpolation, factor interpolation, top rule, two in a row, falling, duplicate step, set range, user's step held, Q1, Q3's quarter, store id, 2 W anchor, root of P below the lowest point, floor, step past 25, set_step range, sorting, no factor refused): every one made `test_pwrtab` fail.

- Store and link rows: 8fa72db9. Ids 880-963 (`EEPROM_PMR171_PWRTAB`, `EEPROM_FIRST_UNUSED` 964) back `pmr171_pwrtab[14][6]` through 84 ConfigEntry rows, default 0 (empty); a compile check ties the range to `PWRTAB_ROWS` x `PWRTAB_POINTS`. Four Transmit rows, as the link writes other settings (SET_VALUE on a table row): "Power table band" (the band index 0-16) and "Power table point" (1-6) pick the point; "Point step" (0 empty, 1-25) and "Point watts" (0.1 W, shown "12.3 W") read and write it. A slot with no row refuses a set. All four are TX rows (refused while transmitting). `Pmr171EepromCal_PwrPoint` maps a slot and point to the store by the board's model.
- Tests changed for the new rows: `test_fmapp` (first unused id 877 to 964) and `test_settings` (the four rows listed as TX rows; the Transmit page's TX count 13 to 17).

## Choices (mine, for review)
- The top rule is applied between consecutive measured points, as §1 says ("walking up a slot's points"), not scaled for points several steps apart.
- "Not rising" is checked only up to the top (fix round, 233a3eab): a table flat past its top, as a PA at its limit reads, is used. Flat up to the top is still refused: the rule needs two weak points in a row, so a table whose last two points read the same and whose point below them is more than 0.3 dB under is refused, not cut at the point below.
- "Points read at 2 W or more": points under 2 W are left out of the drive entirely; a slot with only such points is not measured.
- AM: the set figure is the peak; past the slot's top the peak is the top and the carrier a quarter of it.

## Tests
- Run by hand on the tree committed as 8fa72db9: test_pwrtab ok (0 failures), test_settings 6432632 checks 0 failed, test_uiapps 67890 checks 0 failed, test_fmapp ok, test_menuwalk ok.
- Not yet run when this was written: `tools/build-uhsdr.sh firmware-pmr171` (pid 1877799, log `build/pwr-table-uhsdr.log`, waiting on the machine's build lock behind another job's build) and the full host suite (`make -C firmware check test` under the lock, chained after the build: pid 1891161, log `build/pwr-table-tests.log`; it also merges `origin/master` first if not already merged, and stops on a conflict).

## Radio (the owner there; receive only, no key-up)
1. Flash the image built from this branch (stock backup at hand).
2. Over the link, set "Power table band" 3, "Power table point" 1, "Point step" 10, "Point watts" 123: the row reads "12.3 W".
3. Power cycle; the same rows read step 10 and 12.3 W. A band with no row (12) refuses a set.

## Docs made out of date
`docs/settings-app.md` and `docs/protocol.md` if they list the Transmit rows or store ids; `docs/reports/power-watts.md` §1's free ids (877-1022 free: now 880-963 taken here).

## Fix round (16 Dec 2026, after the co-maintainer's review)
- Merged `origin/master` (49 commits, no conflicts): 02767cdb. Master adds no store ids past 876, so `EEPROM_FIRST_UNUSED` stays 964.
- 233a3eab: the top is found first and "not rising" holds only up to it. New `test_flat_past_top` (steps 24 and 25 both 32 W: top step 20's 30 W, PWRTAB_MAX there) failed on the old code (15 failures) and passes.
- 7b7ab543: the four power table rows moved from 0x1000 + 50-53 to 54-57 (50 is PR #6's "Reset store"; no branch on the remote uses past 50). `test_settings` now checks 0x1000 + 50 holds only "Reset store": failed on the old rows, passes.
- Not changed, the review's "before anything uses the table" points (watts in tenths unlabelled, step and watts saved apart, the web app's backup of one point): for the job that makes drive read the table.
- Second round, 8131a2bb + 0fb5ccb8: the top is also never past the first point of the highest reading, so a saturating table (last two or three points equal) is used. New `test_saturating` failed on 1e9337fa (31 failures), passes. Three old assertions refused tables the coordinator's rule now accepts (`{20,80,80}`, `{20,80,70}`, `{80,180,300,300}`): the first two now refuse a flat run and a dip before the top, the third asserts accepted; `test_pwrtab` 0 failures and `test_settings` 0 failed on 0fb5ccb8.
- Full host suite and `tools/build-uhsdr.sh firmware-pmr171`: log `build/fix-pwr-table-tests2.log`, results in the PR comment.

## Next
The coordinator's merge check. Then the review's three "before anything uses the table" points.
