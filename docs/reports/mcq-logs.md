# mcq-logs: the merge check keeps what a failing step printed (17 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/mcq-logs.md`. Branch `mcq-logs`, from master at 07961821 (after #101).

## Why
#72's check at 942a5b90 gave "firmware check test rc=2" with nothing to say which test failed: the step's output went to /dev/null.

## Done
- fd5e01c5, `tools/merge-check.sh`: these steps now write their output to `build/mc-<step>.log`, written anew each run:
  `mc-swd-tests`, `mc-txtick-tests`, `mc-pmr171-tests`, `mc-web-tests`, `mc-fw-test` (firmware check test),
  `mc-fw-hamlib`, `mc-pins-boot`, `mc-pins-rx`, `mc-pins-neg`. A new `failing RC LOG` puts at most 5 of a failed
  step's lines matching fail, error, not ok or panic (any case) under its rc line in `build/merge-check.txt`, cut to
  200 characters and indented, as `hostcheck` does.
- Defaults chosen: the copied lines have " rc=" written " rc:", so a test's own "rc=3" can't add a name to the
  verdict. The negative pin check (want non-zero) gets a log but no lines: a pass there prints nothing to show.
  `-tests` in the names keeps them apart from hostcheck's `mc-txtick.log`.
- fd5e01c5, `tools/test-merge-check.sh`: the stub prints `STUB_FAIL_LINE` 7 times when set. New case "a failing
  step's lines reach the record" (result exactly "FAIL: firmware check test", the line in the record with rc:), and
  "at most 5 failing lines, the whole output in build/mc-fw-test.log" (5 in the record, 7 in the log).

## Tests
- `tools/test-merge-check.sh` on fd5e01c5: 15 of 15 ok.
- The same test against master's merge-check.sh (`tools/test-merge-check.sh origin/master`): 13 of 15, both new
  cases fail (no line in the record, no log file). No real merge check run: the coordinator queues one.

## Not done
- Not in the brief's list, still sent to /dev/null: `app cargo tests` and `mockup render`. Same change would fit them.
- `hostcheck` copies its lines with " rc=" as is; not changed here.

## Next
Coordinator: queue the merge check on this branch; review the draft pull request.
