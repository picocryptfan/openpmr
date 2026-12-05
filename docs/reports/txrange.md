# txrange-1 report: Regional TX range adds the region's services
Branch `txrange`, code commit df7e9be0 (main repository only; the fork is unchanged, its glue calls txp_check_tx as before).
- Added `txp_services[region]` (`firmware/txpolicy/txpolicy_plans.c`), which Regional checks after the ham plan. Each row runs from the first channel to the last channel of a set in `firmware/chansets/chansets.c`, with FM's 8 kHz span either side, so every channel fits in FM or AM. Edges in MHz: CB 26.957-27.413 (all five regions); marine ship TX 156.017-157.433 (all five regions); MURS 151.812-151.948 and 154.562-154.608 (ITU 2, US); FRS/GMRS 462.542-462.733 and 467.542-467.733 (ITU 2, Canada, US); PMR446 445.99825-446.20175 (ITU 1 only).
- Brief and code differ: chansets has no PMR446 set, so that row uses the 16 channels (446.00625-446.19375, ECC/DEC/(15)05) with the same margin. Chansets gives Canada no MURS, so Canada gets none. Weather channels and AIS 87B/88B stay refused under Regional.
- Every row lies inside the hardware bound, which is checked first. The policy has no per-service mode or bandwidth rules, so none were added.
- Unchanged: Filters (the default), Wide open, TX lock and its default, the SWR trip and every other protection, and region None (its services entry is empty; Regional with no region still refuses with "Pick region 1st").
- Before this change, the new tests didn't compile: `txp_services` didn't exist, and Regional refused CB 1 with REGION_BAND.
## Tests and checks (on df7e9be0)
- test_txpolicy (new t_services): in ITU 2, Canada and US, Regional allows one CB, one marine, one MURS (refused in Canada) and one FRS channel, and refuses a frequency 1 Hz past each edge in FM; it also allows PMR446 in ITU 1 and keeps the key-up path, PA and TX lock rules. Filters and Wide open give the same answers in every region. Result: all passed.
- test_chansets (new t_regional_agrees, now linking $(TXP)): every channel each region's sets transmit on is allowed in its own mode and in AM and FM; every service row starts and ends a set channel ±8 kHz. Result: 1294 checks, 0 failed.
- The full `check test` run was stopped on the coordinator's word; the merge check runs it. No menu text changed, so there was no panelsim run.
- `tools/build-uhsdr.sh firmware-pmr171`: stopped unfinished after about 10 min with an empty log (its guard was waiting, by the look of it); not run.
## Docs out of date
- `docs/test-record.md` B3 says "the region's bands"; it could add a CB or marine key-up step. Not edited.
## Next
- If the build line above doesn't show warnings 37, the flash guard passing and bank 1 free, run `tools/build-uhsdr.sh firmware-pmr171` and `tools/check-pmr171-layout.sh <elf>` on df7e9be0 or the merge.
