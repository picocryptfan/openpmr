# app-strip: an operating strip always in view, and one mode list

Agent: pmr171-dev, Opus high (web app code). Call budget 50, hard: 8 for reading, 25 for the code and tests, 10 for screenshots and checks, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, a screenshot you looked at). Written 11 Dec 2026 by the coordinator.

## Why
The owner wants an app "to compete with $1000's of dollar professional software" (9 Dec 2026). `docs/app-review.md` (branch `app-review`, `git show aca0cb51:docs/app-review.md`) § 2 and § 3 jobs 2 and 3: Hold to transmit sits below the fold once control is given (the two control notices take about 210 px on a laptop, 240 px on a phone, and the scope starts at the phone's bottom edge); and the page has two mode lists that disagree (Mode, from `O.MODES`, and Decoder mode, from `O.RADIO_MODES` and the radio's Mode row `O.MODE_ROW`).

## Start
Worktree `/home/user/Work/pmr171-wt/app-strip`, branch `app-strip` (main only; based on `web-load`, which fixed the load error and added `tools/page-load.js`). Read `STYLE.md` in `~/claude-guides/claude-style-guide/` § 1 and § 2 in full first. Then by search: app-review § 1-3, `web/index.html` (the top of the page to the scope), `web/app.js` (the id list, the mode lists, control and PTT), `web/oproto.js` (`MODES`, `RADIO_MODES`, `MODE_ROW`), the tests in `web/test/` that touch them, and how `tools/page-load.js` drives the demo.

## What to do
1. **The strip.** Dial, mode, filter, power, the meters and Hold to transmit always in view once control is held: a top bar on a laptop, a bottom bar on a phone (by width). The two control notices fold into one line while control is held, and come back in full when it isn't. Nothing in TX behaviour changes: the same PTT code, refusals and TX state.
2. **One mode list.** The radio's own list (the Mode row, `RADIO_MODES`), with the sideband shown beside it, in place of Mode and Decoder mode. Picking a mode sends what Decoder mode sends today (SET_VALUE on the Mode row); the shown mode follows what the radio reports. Say what the old Mode list did that the Mode row doesn't (for example a mode the row lacks), with its source; if something would be lost, keep it and say how.
3. **Tests.** Node tests for the mode list's mapping both ways and the strip's show and hide by control; each fails with its line taken out. `tools/page-load.js` still passes; extend it to check the strip's PTT is inside the viewport at 1366x768 and 390x844 after Ask for control.
4. **Look at it.** Headless chromium screenshots of the demo at 1366x768 and 390x844, before and after, light and dark; Read each and say what changed. Shots stay in `$CLAUDE_JOB_DIR/tmp/as-*`, never committed.

## Leave alone
Firmware, `uhsdr/`, `pmr171/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`; the rest of the page's sections. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/as-*`; delete the browser profiles you make.

## Checks and report
`tools/capped.sh timeout 300 node --test web/test/` all pass with the count; `tools/page-load.js` passes. Commit and push after each item. Report `docs/reports/app-strip.md`, at most 15 lines: what changed, the screenshots' findings, what the radio check should confirm (the Mode row's side effects on the radio). Hand back at most 3 lines.
