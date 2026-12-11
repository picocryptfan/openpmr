# web-load: the app throws at load since test.10; fix it and make every merge check catch it

Agent: pmr171-dev, Opus high (web code and a check every merge runs). Call budget 30, hard: 5 for reading, 15 for the fix and the test, 10 for checks and the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/app-review.md` § 0 (branch `app-review`, aca0cb51; `git show aca0cb51:docs/app-review.md`): `web/app.js:33` throws at load because the id list at `web/app.js:8-11` lacks `'radio-mode'` (added to `index.html:208` by 200aad3e, 10 Dec 01:58 UTC, which is in the published test.10). Connect, Try the demo and Theme then do nothing, in the desktop app too (`app/tauri.conf.json:7` points at `../web`). The 282 node tests passed because none loads the page. A rule already says a page counts as working only once rendered headless with no script error; nothing ran it.

## Start
Worktree `/home/user/Work/pmr171-wt/web-load`, branch `web-load` (main only). Read by search: app-review § 0, `web/app.js:1-40`, `web/index.html` (the script tags), `tools/merge-check.sh:26` (how web tests run), `docs/release-checklist.md` (where a test build's web app is checked), README's `## Known bugs`.

## What to do
1. Add `'radio-mode'` to the id list. Then make a missing id fail loudly in one place (the lookup names the id) rather than as a later `undefined` call.
2. A page-load test: headless `/usr/bin/chromium` loads `web/index.html` from the worktree and fails on any uncaught error or console error, in two cases: as is (then click Try the demo and Ask for control, and check the demo radio answers: the frequency shows), and with Web Serial absent. It runs from `tools/merge-check.sh` under `tools/capped.sh` with a timeout, prints one summary line, and fails the check on an error. It must fail on today's master (run it there first and show it) and pass with the fix. If chromium can't run headless here, say why and stop.
3. `docs/release-checklist.md`: the page-load test is a step for every test build.
4. README `## Known bugs`: one line: in test.10 the web and desktop app don't start (a script error at load); fixed for the next test build. Public text rules: plain, Canadian spelling, no tester named.

## Leave alone
Firmware, `uhsdr/`, `STATUS.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`, the rest of the web app's behaviour. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/wl-*`; delete the browser profiles you make.

## Checks and report
`tools/capped.sh timeout 300 node --test web/test/` all pass with the count; the new page-load test fails on master and passes on the branch (both shown). Commit and push after each item. Report `docs/reports/web-load.md`, at most 12 lines. Hand back at most 3 lines.
