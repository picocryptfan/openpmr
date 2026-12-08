# tuner-switch: report

Branch `tuner-switch` in both repositories (main from 430f5f88, fork from 8a915088). Running record; final at the end of the job.

## Item 0 (settings-g89's Next 1-2)
- Running on an export of 430f5f88/8a915088 (with the submodules) in the job's scratch folder.

## Items 1-3
- Core (`firmware/tuner`): `tun_key` (the TUNE key as the stock's handlers), `tun_icon` (the strip's T), `tun_swr_trip_held`; `tun_t.failed`. Main view: `mv_tuner_rgb`. Fork glue: key through `tun_key`, `Pmr171Tuner_Icon`, `Pmr171Tuner_SwrHeld` into txprotect's `swr_scan`, the T in the strip's right. panelsim: scenes tunoff, tunon, tunmatch, tunfail with a `some` colour check.

## Next
- Show each new check failing with its behaviour out; panelsim, the build and the checks on the final commits.
