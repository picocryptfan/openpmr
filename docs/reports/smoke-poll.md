# smoke-poll report (3 Dec 2026)

- Added `until(expr, ms)` (polls the page every 100 ms, 10 s default, returns the last value). All fixed waits replaced by polls of the condition the next check reads, and the old poll loops (settings, FT4, JS8, CW) use it too. Three waits after settings/FT8/JS8 changes were dropped: the next poll covers them.
- Fixed waits kept: 1600 ms in "mouse hold transmits past the 1 s keep-alive" (the test is elapsed time), and 200 ms before screenshots after a theme or size change (render settle, nothing to poll).
- Browser: spawned detached (own process group); the group is SIGKILLed on exit, error, SIGINT, SIGTERM, SIGHUP, and at the 120 s cap, which prints "gave up after 120 s" and fails.
- Pre-existing failure fixed: "menu reads into the Settings view" expected 28 rows but the page now shows 42 (39 settings); updated to 42 and waits for the "Read N settings" line. It will drift again as the menu grows.
- Runs (commit 'web-smoke: poll the page...' on smoke-poll): quiet 47, 42, 42 s, all passed. Loaded (4 busy loops): 50 s, passed. `timeout -s TERM 5`: 0 Chromium left (the `pgrep -fc sp-run` count of 1 was only my own shell wrapper). `node --test web/test/`: 152 pass.
- Steady enough for `merge-check.sh`: yes, my view (4 clean runs, one under load); it takes about 45 s.
- Next: nothing owed. If the settings row count keeps drifting, compare it to the page's own "Read N" count.
