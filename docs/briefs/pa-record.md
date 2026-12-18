# Brief: pa-record (queued 16 Dec 2026; start once PR #30 is merged)
Model Opus, effort high. Budget about 25 calls. New branch `pa-record` from `origin/master` with #30 in it: `tools/wt-new.sh pa-record origin/master`.

## Goal
`docs/reports/power-watts.md` §5 job 4 (pa-safety job 3): the keyed supply voltage, and the receive voltage just before the key-up, in the last key-up record (`meters_txlast_t`, `pmr171_txlast`, now TXL2 with raw counts after #30) and in `tools/swd/run.py diag`'s "last key-up" line. §4 needs the drop to estimate supply current. Keep the record's magic, size and `TXL_WORDS` in step; `run.py diag` still reads older records.

## Done means
A host test each for the record and the diag line that fails without the change, the touched test binaries passing, `tools/build-uhsdr.sh firmware-pmr171` once, a draft PR. Report `docs/reports/pa-record.md`, at most 80 lines.

## Rules for this job
Work only in your worktree. Commit identity `trashphyer <trashphyer@pm.me>` (set). Plain one-line messages, no trailers. Push after each commit. Never run the full host suite (the merge-check queue does); leave nothing running or waiting on the build lock; other jobs' builds may hold the lock: wait, never stop them. No radio, no key-up. Never guess. Reply in at most 15 lines.
