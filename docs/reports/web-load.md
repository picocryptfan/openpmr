# web-load report (11 Dec 2026, branch `web-load`)

1. Fix, 7c6e05a1: `'radio-mode'` added to the id list in `web/app.js`; the lookup now throws `app.js: no element with id "<id>" in index.html` for a missing element (checked by adding a fake id: the page-load test failed naming it, then reverted).
2. Page-load test, 7d21aa5b: `tools/page-load.js` (headless `/usr/bin/chromium` over DevTools, no new dependency). Cases: as is (Try the demo, Ask for control when shown, the frequency must read `N.NNN.NNN` within 10 s) and with Web Serial deleted (the no-serial notice must show, then the same demo). Fails on uncaught errors, console.error/assert and Log errors. In `tools/merge-check.sh` as `web page load rc=N: <summary>` under `tools/capped.sh timeout 120`; the verdict awk counts it.
   - On 7d21aa5b (master's app.js): `page load: 2 of 2 cases failed; FAIL as is: Uncaught TypeError: Cannot read properties of undefined (reading 'add') (app.js:33)`, same for no Web Serial, rc=1.
   - On 7c6e05a1: `page load: pass, 2 cases; ok as is; ok no Web Serial`, rc=0.
3. `docs/release-checklist.md` 2.4 (dcd2d977): the page load for every build, test builds included; 2.3's suite list names it.
4. README Known bugs (d4569541): test.10's web and desktop app don't start; fixed for the next test build.

Tests on 7c6e05a1: `node --test web/test/` 282 pass, 0 fail. The full merge check was not run (it builds firmware). Profile dirs: `$CLAUDE_JOB_DIR/tmp/wl-profile-*` (or `build/` when unset), removed on exit.
Next: the coordinator merges `web-load`; nothing left in this job.
