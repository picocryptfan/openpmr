#!/usr/bin/env bash
# Usage: tools/ci-step.sh NAME CMD...   one step of .github/workflows/pr-checks.yml (issue #9)
# Runs CMD with its whole output in build/ci/NAME.log (the workflow keeps the logs of a failed job as an
# artifact), then prints, and adds to the job's summary page, one line "NAME rc=N: <the log's last line>" (a
# test run's counts) and, on a failure, up to 10 failing lines (fail, error, not ok, panic: the test names).
# Exit code is CMD's.
set -u
name=${1:?usage: tools/ci-step.sh NAME CMD...}; shift
[ $# -gt 0 ] || { echo "usage: tools/ci-step.sh NAME CMD..." >&2; exit 2; }
mkdir -p build/ci; log=build/ci/$name.log
"$@" >"$log" 2>&1 </dev/null; rc=$?
out=$(echo "$name rc=$rc: $(grep -a . "$log" | tail -1 | cut -c1-200)"
  [ "$rc" -eq 0 ] || grep -a -i -m10 -E 'fail|error|not ok|panic' "$log" | cut -c1-200 | sed 's/^/  /')
echo "$out"
[ -z "${GITHUB_STEP_SUMMARY:-}" ] || printf '```text\n%s\n```\n' "$out" >>"$GITHUB_STEP_SUMMARY"
exit "$rc"
