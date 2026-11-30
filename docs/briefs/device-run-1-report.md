# device-run-1-report: finish the device-run-1 report from the run records

Agent: pmr171-dev, Sonnet medium (a test record). Call budget 14, hard. Written 30 Nov 2026 01:51 UTC by the coordinator. Trace lane, no device calls.

## Why

device-run-1 (`docs/briefs/device-run-1.md`) ran steps 1-5 read-only over SWD. Its report on branch `device-run-1` (`24df4c9`) has steps 1-2. The rest ran later: step 4 `verify-app` and step 5 `gpio --label rx` passed (records `~/Work/pmr171-re/swd/runs/20261130T0127*` and `20261130T012941Z-*`), step 3 `eeprom-cache` refused at 01:28 UTC on the old guard and again at 01:49 UTC on the fixed one (`20261130T014927Z-eeprom-cache.txt`): the stock fills its RAM copy only during a save (`docs/reports/eeprom-guard-2.md`).

## What to do

Work in `~/Work/pmr171-wt/device-run-1` (branch `device-run-1`); first merge `origin/master` into it (a merge commit; no conflicts expected).

1. Steps 3-5 in `docs/reports/device-run-1.md` as the brief's step 3 says (row, exit code, summary lines, record name, what it settles). Step 3: both runs, the old guard's reason and the new one's, and that `save-poll` then caught a save the owner started (long-press MENU twice) and kept the copy (records `20261130T024846Z-save-poll.txt` and `20261130T024855Z-save-poll.txt`; name the folder only, no hash). Later device events (the first flash at 02:52, the receiver spikes) belong to `first-boot-2` and `docs/device-runs.md`, not this report.
2. The comparisons the brief names: step 5's pin modes against `docs/pin-map.md`'s TX-side rows, step 2's expander outputs against `docs/reports/expander-bus.md`, step 1's revision and RDP level, step 4's hash result. Each new board fact in "Facts for docs".
3. Keep the report at most 80 lines.

## Leave alone

No device calls, no `openocd`. The masking rules in `docs/briefs/device-run-1.md` (Leave alone) hold: no calibration bytes, no EEPROM hash, no MCU unique id, no serial numbers.

## Done when

The report is pushed on `device-run-1`. Hand back at most 8 lines: steps 3-5 in one line each, the comparisons' mismatches, the facts for docs.
