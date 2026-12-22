# Merge-check web and panelsim failures, 16-21 Dec 2026

Branch `web-flakes`, from master 68c7a0ff (after #221, `fix-stockbackup-flake`). Brief: `web-flakes`.

## The failures (from `~/.local/state/openpmr/mcq.log`)
`build/mc-<step>.log` is written anew each run, so a failed run's log survives only when no later run used that
worktree. The run heads were compared with `git diff --stat` and `git log` between the failing and the next head.

| Run (UTC) | Step | Head | Next run | Flake? |
|---|---|---|---|---|
| 16 Dec 20:41 pwr-table | panelsim | 60e1246e | b8dafe29 passed | no: stubs added (c1f559e2, b8dafe29) |
| 17 Dec 04:11 txprotect-trips | panelsim | 8cf834bf | e8454073 passed | no: stub added |
| 17 Dec 19:22 swr-trip | panelsim | 258935f2 | f3cdf5a3 passed | no: stub's arguments fixed |
| 18 Dec 07:40 feat-ft2-radio | web tests | d72f139a | 4cd709b4 passed | no: codec and vector fixes (76355bfc, d56cb94d) |
| 18 Dec 08:06, 09:00 cw-fix | panelsim | 33031c5e, c53e5990 | 0f2787e7 passed | no: stubs, then menu-walk row counts |
| 20 Dec 05:41 check-191 | panelsim | bc63ba8d | ac7fc635 passed | no: stub added (d7c10596) |
| 20 Dec 19:01 check-133 | web tests | 2509811f | eb9d42f9 passed | no: vector count fixed (f980ce5f) |
| 21 Dec 04:30 check-203 | panelsim | 31be391c | bf0988a3 passed | no: build glue fixed (a80d4723) |
| 21 Dec 06:01 check-206 | web tests | 3bb9dbfd | 50df783b passed | yes: same tree; stockbackup channel 38 asked twice (`stockbackup-flake.md`) |
| 21 Dec 10:35 check-163 | panelsim | 830219a2 | none yet | no: log survives, "link: 1 undefined: Pmr171Meters_PwrRestart" |
| 21 Dec 15:17 check-218 | web tests | aa0bd144 | aa0bd144 passed | yes: same head; which test is not known (log overwritten) |

Every panelsim failure was a real link or count error, fixed by the next head: no panelsim flake was found, so
panelsim was not changed or load-run. Two web failures are flakes. aa0bd144 holds neither #221 commit (12515f68,
fc1a1967), so check-218's flake may be one #221 fixed; not shown either way.

Added by the coordinator: check-115, 21 Dec 17:39 (head 874a57fe), "firmware check test": `make: *** [Makefile:227:
test] Error 124`, `test_chanstore` stopped by its `timeout 120` (`firmware/Makefile:227`), load 15-21. The same check
passed at 18:19 (log line "check-115: done rc=0 result pass").

## test_chanstore (firmware/Makefile:227, `timeout 120`)
Built from 8b20de9d with `make build/test_chanstore`, timed with bash `time`:
- Beside merge check check-115 (load 19.4-19.8): 91.2 s and 87.5 s wall, 44.2 s and 44.3 s CPU (user), rc 0.
- Beside check-115's end and check-248's start plus 16 capped busy loops (load 30.5 at the end): 147.5 s wall, rc 0
  (its CPU figure is not usable: the loops' time was counted in it).
- So its wall time grows with load: about 44 s of CPU, stretched by the share it gets. 120 s holds at load 20 with
  about 30 s to spare, and not at load 30. Alone on an idle machine: not measured.
- Not changed here. The limit it needs: at least 150 s at load 30; 300 s (what `test_datac` has, line 230) leaves 2x.
  The other way is to cut its 44 s of CPU; which part of `test/test_chanstore.c` uses it is not known.

## Web tests on master since #221 (read, not run under a stall)
- Fixed by #221 and shown there: the stockbackup 20 ms wait, demo-caps' 20 ms tick, serial-update's 100 ms ACK wait.
- Still on the real clock: `serial-update.test.js` ACK wait 1500 ms (`stockbackup-flake.md` says the margin is 1.5 s,
  not zero); `web/link.js:104` reply wait, 1000 ms by default, used by 16 test files: a stall over 1 s fails a test.
  `web/test/dfu.test.js:270-273` asserts `rom.busy > 10` within a 3 s real-clock cap, 50 ms polls (line 53): fails
  only if the polls average over 300 ms apart. None of these was seen to fail; not shown either way.
- Safe: the `xferTimeoutMs: 30` dfu tests (lines 276-300): the stand-in answers from `async` methods (lines 42-74), so
  the answer settles in a microtask, before any timer can run.

## Load runs (12 or 16 capped busy loops, `timeout` each, stopped by pid)
- Master's whole `web/test/` (8b20de9d, web files as 68c7a0ff), 12 loops, load 19.7: 1 run, 333 passed, 0 failed, 57 s
  (the step's limit is 300 s). The other runs were stopped when the coordinator asked for runs under 5 minutes.
- The 10-run before/after counts the brief asks for were not done: each segment waited on a merge check (check-115
  17:42-18:19, check-248 from 18:21), and the job ran out of calls. No flake was reproduced, and no code was changed.
- Every loop and run was stopped by pid; checked with `ps -o pid= -s <sid>` printing nothing.

## Next
1. Coordinator: pick test_chanstore's limit (300 s, or cut its CPU time) and give it to a job; nothing here changes it.
2. Before/after under load: the three files #221 changed, from 1e3423c9 (before) and 68c7a0ff (after), 10 runs each,
   12 loops, segments under 5 minutes, none while a merge check runs (script `all.sh` in this job's scratchpad, not
   committed; lost at a reboot).
