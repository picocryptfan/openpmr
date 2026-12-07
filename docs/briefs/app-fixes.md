# app-fixes: the app's known bugs before the next beta

Agent: pmr171-dev, Opus high. Call budget 45, hard: 8 for reading, 25 for the fixes and their tests, 12 for the checks and the report. Written 7 Dec 2026 14:11 UTC by the coordinator.

## Start

Worktree `/home/user/Work/pmr171-wt/app-fixes`, branch `app-fixes` (main 8327d125). Read by grepping and reading ranges only. `docs/working.md` has the checks.

## What to do

1. **The firmware list wants a GitHub token.** The repositories are public since 6 Dec 2026, so listing `picocryptfan/openpmr`'s releases (pre-releases too) needs no token. Find where the app lists releases (grep `releases`, `token` in `web/`), list them without one, and when GitHub refuses (rate limit, offline) say why in plain words and offer the built-in firmware. A token stays optional, for the private repository only. Works in the browser page and in the native app (`app/`, Tauri 2: check its CSP and HTTP allowlist for `api.github.com` and the release asset host).
2. **The name.** The page calls itself "PMR-171 web app" (`web/index.html` title and heading). The name is OpenPMR: the title, the heading, the web manifest, the Tauri window title and product name, and any "web app" wording a user sees. The radio model stays PMR-171 where it means the radio.
3. **"did not answer HELLO" after an update.** Right after an update the app shows one "did not answer HELLO" line before it connects, because the restarted radio takes about 2.5 s to answer. Wait quietly and retry for as long as a restart can take (at least 10 s) before saying anything; say it only if it never answers.

Each fix gets a host test (`node --test web/test/`, and `cargo test` in `app/` if `app/src` changes) that fails before the fix.

## Checks

`node --test web/test/` rc 0 with the count; `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/app-fixes-smoke` no FAIL; `cargo test` in `app/` if `app/src` changed.

## Report

`docs/reports/app-fixes.md`, at most 15 lines: each cause with its line, each fix, the tests and whether each failed before, the checks, Next. Commit it alone, push. Hand back at most 3 lines.

## Rules for every job tonight

The owner, 7 Dec 2026: "FULL STEAM AHEAD ON BUG FIXES AND NEW BETA RELEASE". Three jobs run at once: `app-fixes` (web and app), `settings-finish` (Settings rows), `ui-fixes` (main view, Apps grid, keys). Stay inside your own files; if you must touch a file another job owns, say so in the report instead. Builds only through `tools/build-uhsdr.sh` (it waits for the build lock). No `openocd`, no radio, no USB serial port: the coordinator does every device run. Tests and runners through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/<job>-*`, never `/tmp`. Never `STATUS.md`, `README.md`, `CHANGELOG.md` or `docs/status-archive.md` (the coordinator writes them at release). Commit and push after each step. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.
