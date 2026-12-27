# vu-bench-9: the bench image that proves 2 m's power rule and its other modes

Bench only, on Aram's radio, never a release (`docs/reports/vu-bench.md`). Running record; no firmware was built by this job.

- Merge of `vu-2m-next` (f2ce595fe) into `vu-superhet` (e26f29ef7): 599 commits, 37 files with conflicts. The release's tools and
  lists were taken where both had them. The bench image keeps its own guards; the release's V/UHF code is unchanged without the flag.
- The DAC reference the image is checked against had been taken out of `firmware/txswitch` on the release side. It is back as it was,
  in `firmware/vubench` alone. No new value.

## Next
Host tests of the bench image adapted to the merged glue, new tests for the run words, the sheet, a mutation check.
