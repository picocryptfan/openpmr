# smoke-poll: make the web page smoke test wait on the page, not the clock, and never leave a browser behind

Agent: pmr171-dev, Sonnet (a test tool's waits, mechanical). Call budget 22, hard: about 3 for reading, 10 for item 1, 4 for item 2, the last 5 for checks and the report. Written 3 Dec 2026 15:50 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/smoke-poll`, branch `smoke-poll` in main (from local master c96f35a) and the fork (`uhsdr/`; not changed). Read `tools/web-smoke.js` whole (126 lines). Why: its 29 fixed waits (`wait(800)` after the page loads, `wait(1200)` after the demo click, and so on) fail when a build loads the machine. "demo connects" failed while the page itself connected fine. And a run cut off by `timeout` left 7 headless Chromium processes running for 25 minutes, because `ch.kill()` sits in a `.finally` that never ran.

## What to do

1. **Waits:** add `until(expr, ms)`: it evaluates a page expression over the existing CDP link every 100 ms until it's truthy, or gives up after `ms` (default 10 s) and returns the last value, so the check that follows fails with what it saw. Replace each fixed wait with an `until` on the condition the next check reads (the page's load, the demo's "Connected" line, a panel shown, a list filled). Keep a fixed wait only where there's nothing to poll, and say which and why.
2. **No browser left behind:** Chromium is killed on every way out: normal end, a thrown error, SIGINT and SIGTERM (as `timeout` sends), and an overall cap inside the script (say 120 s) that fails the run with "gave up after N s". The cap also covers the process group, so Chromium's child processes go too.

## Leave alone

`web/` (no page changes; if a page truly needs a ready flag, put it in Next), `tools/merge-check.sh`, everything under `firmware/` and the fork. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch, including the run's `out` folder, under `$CLAUDE_JOB_DIR/tmp/sp-*`, never `/tmp` and never the shared `tmp/ws1`. Stop every run you start, and check no `chromium` with your profile path is left, before you hand back.

## Checks

`node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/sp-run` three times in a row, each in the foreground with the Bash tool's timeout above the script's cap: all pass each time, with the run times. One more run under load (`timeout 60 sh -c 'while :; do :; done' &` four times, killed after the run) passes. One run cut off with `timeout -s TERM 5`: no Chromium left (`pgrep -fc sp-run`). `node --test web/test/` whole still passes. Commit and push after each item (`git push -q -u origin smoke-poll` the first time).

## Report

`docs/reports/smoke-poll.md`, at most 12 lines: the waits replaced and any kept, the cap, the run times quiet and loaded, the cut-off run's leftover count, whether it's steady enough to add to `merge-check.sh` (your view, not done), Next. Commit it alone. Branch pushed. Hand back at most 4 lines.
