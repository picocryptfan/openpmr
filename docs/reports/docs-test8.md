# docs-test8: report

Branch `docs-test8`, merged `origin/docs-test7` (6d94fdc2) first, with a merge commit.

- README.md, docs/public/facebook-post.md, docs/tester-guide.md updated for test.8; the TX lines keep their `<!-- TX -->` marks. Everything new is under "not tested on the radio": the reports show only computer tests (panelsim, host tests) for all 14 branches; none shows a run on the radio.
- Read by search: all 14 reports. tuner-start and nor-flash are only on their branches (`origin/<name>`), not in this tree.
- flash-design (design only) and store-v2 are not in the docs as features.
- Test plan §3 changes: intro says test.8's tuner switch and its checked reports; T4 now has a short TUNE (twice: "Tuner on", T white; "Tuner off", T grey; no carrier) before the hold; T8 names the SWR trip's range (2 to 10, no off, from tuner-switch's report: row 426, TXPR_SWR_MIN 2). T0-T3, T5-T7 checked, unchanged.
- Facts I took from the brief, not from a report: "the NOR read found no chip". nor-flash's report says only that the chip's answer is open for the radio.
- Not known: whether the tuner-switch/owner-asks part 2-3 fixes pass panelsim (their reports end "not run"); the docs say "built and tested on a computer" only where a report shows tests passing.
- Left alone: STATUS.md, CHANGELOG.md.
