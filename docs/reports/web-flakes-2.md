# web-flakes-2: four serial-update web tests failing under load

Brief: `web-flakes-2` (21 Dec 2026). Branch `web-flakes-2` from `origin/master` 81c55f29. Fix commit 207d4e85.

## Cause
- The page's confirm wait: `web/serial-update.js:203` sets `confirmEnd = now() + confirmMs` from the UPDATE_BEGIN answer, and `:224` gives up with "The radio didn't start the update" (kind `refused`) if the radio still shows CONFIRM after it. `now()` is `Date.now()`.
- The test rig (`web/test/serial-update.test.js`, `rig()`) set `confirmMs: 2000` and `doneMs: 3000`; the cable hand-over test set `confirmMs: 2000` with the port gone 1.5 s.
- The stand-in radio presses 5 ms after UPDATE_BEGIN, but the handoff to its writer takes host time. Measured with a local timing print (not committed), this file alone at load 21 on 8 CPUs: BEGIN answer to the writer's first state 0.34 s over Bluetooth, 0.95-1.07 s over USB, and 2.006 s in the cable hand-over test (it passed because the writer's state arrived before the next check). Under heavier load the 2 s ran out. Where the 0.3-1 s goes inside the process was not profiled: not known.
- `serial-update.js` is right for a real radio (45 s confirm wait, the radio's notice is 5 s): unchanged.

## Fix (207d4e85, test file only)
- `CONFIRM_MS = 45000` (the page's own default) and `DONE_MS = 60000` in the rig and the cable hand-over test. No test waits on either running out except the one that never presses, which keeps `confirmMs: 50`. `linkCapMs: 300` and `ACK_MS` are unchanged: tests wait on the link cap running out, and the ACK wait was handled by #256.
- Default chosen: `DONE_MS` raised too (same real-clock wait, after UPDATE_END), though it didn't fail here.

## Runs under load
Script: `~/.local/state/openpmr/jobs/web-flakes-2/load-runs.sh` (local), each round 6 copies of the file at once beside 8 busy loops at nice 10, machine load 21-26 from other work before starting. No merge check was running.
- Before (81c55f29): 5 rounds, 30 file runs; round 3 failed 3 of 6 copies, each on "5 refusals at one offset" with "The radio didn't start the update".
- After (207d4e85): 5 rounds, 30 file runs, all 16 tests passed in each (0 failing).

## Not done
- Full web suite not run (the merge-check queue runs it).
