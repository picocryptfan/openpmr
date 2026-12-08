# docs-test8: README, the post, the tester guide and the TX test plan for 1.0-beta1-test.8

Agent: pmr171-dev, Sonnet (docs). Call budget 30, hard. Never guess (a hard rule since 8 Dec 2026): a feature is "works" only where a report shows it tested on the radio; built and tested only on this PC is "not tested on the radio". Read `~/claude-guides/claude-style-guide/STYLE.md` in full first (public text).

Worktree `/home/user/Work/pmr171-wt/docs-test8`, branch `docs-test8` (main 0f815999 = master). First merge `origin/docs-test7` (6d94fdc2: test.7's README, post and tester guide, its TX lines marked `<!-- TX -->`), with a merge commit.

test.8 = test.7 plus these branches; read each one's report by search (`docs/reports/<name>.md`, the summary lines and Next only): settings-g89, tuner-switch, tuner-start, owner-asks, scope-out, js8-words, js8-first, nor-flash (the BK4819 fix; the NOR read found no chip), app-aprs, scope-draw, decoders-mode, app-hfss, app-text, flash-design (design only). The storage change (store-v2) is NOT in test.8.

1. `README.md`: what works, what doesn't, what isn't tested, known bugs, for test.8; keep the TX lines marked as docs-test7 did (TX is not yet tested on the radio).
2. `docs/public/facebook-post.md`: test.8's post, under STYLE.md; marked lines as above.
3. `docs/tester-guide.md`: the new behaviour a tester meets: TUNE short turns the radio's tuner on and off with the T icon (off grey, on white, matched green, failed grey), long TUNE says the tune is held off; the SWR trip's lowest setting 2 with no off; the model question at start-up on a radio that isn't a PMR-171 (TX at the user's own risk); 70 cm FT8 at 432.174 MHz; the APRS tile (receive only); the scope drawn by our own code.
4. `docs/test-plan-2026-12-07.md` §3 (the TX tests T0-T8): check each step against test.8's behaviour (TUNE short now switches the tuner; the SWR trip setting's range; anything the reports change) and fix the steps; say each change in the report.

No legal commentary, Canadian spelling, they/them, the name OpenPMR. Leave `STATUS.md` and `CHANGELOG.md` alone (the coordinator writes the version and changelog commit). Commit and push after each file. Report `docs/reports/docs-test8.md`, at most 12 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
