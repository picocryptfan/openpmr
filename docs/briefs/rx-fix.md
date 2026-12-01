# rx-fix: image G receives nothing; the band path never applies

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 40, hard (room for the checks run): about 6 for reading, 20 for the cause, the fix and tests, 6 for the checks, the last 8 for the plan and the report. Written 1 Dec 2026 13:55 UTC by the coordinator. Worktrees `~/Work/pmr171-wt/rx-fix` and its `uhsdr/`, branch `rx-fix` in both, from master `101e9bd` and fork `08f63704` (image G).

## Why

The owner on image G, 1 Dec 2026 13:50 UTC: "there is no signal. it doesn't seem to recieve". The `diag` row at 13:54 UTC (record `~/Work/pmr171-re/swd/runs/20261201T135427Z-diag-g-norx.txt`, local only): band path 91 calls, 0 failed variant reads, last apply -1 (never applied), last frequency 145,018,000 Hz; every expander output still at start-up (0:0x4028 1:0x408e 2:0x1840 3:0x0c00 4:0x1080 5:0x4400 6:0x5ab4 7:0x0803); `dim_ticks` moving (the audio interrupt runs). Image F read the same, at 186.9 MHz. So in 91 tunes `rfp_apply` never ran once.

## Read only

`docs/reports/expander-rx.md` (item 3, what it found and fixed), `docs/reports/expander-audit.md` (rows 3, 4, 7 and the latch), `firmware/rfpath/rfpath.[ch]` and its test, the fork's `drivers/pmr171/pmr171_rfpath_glue.c` and its caller `RadioManagement_SetHWFiltersForFrequency` (`drivers/ui/radio_management.c`), the stock's tune reads in `~/Work/pmr171-re/swd/runs/*-tune-*.txt` (the `0x24000b20:` line).

## What to do

1. **Cause, with evidence:** why every call ends before `rfp_apply`: what `rfp_target` returns for the frequencies UHSDR passes (units, a scale such as Hz x 4, a band table gap, the variant, an early return in the glue). A host test that feeds the glue's path the values UHSDR passes for 3.7, 7.1, 14.074, 28.5 and 145 MHz and fails on today's code. Fix it; the test passes. Say whether 2 m and 70 cm have a target, and if not, what the stock's reads show for them.
2. **What else could still give silence** once rows 3, 4 and 7 move: rows 5 and 6 (the receive source latch and its strobe), the audio source, the antenna path. For each, the `diag` field that would tell it apart on the next run; add the cheap ones to the `diag` row (fork symbol plus `tools/swd/run.py`, with a test).
3. **Plan** in `docs/device-runs.md`, under the keys plan: on the next image, `diag` at 3.7 LSB, 7.1 LSB, 14.074 USB, 28.5 USB and 145 FM, and the owner says what they hear at each.
4. **Report** `docs/reports/rx-fix.md`, at most 30 lines: cause, fix, commits, tests, the diag fields, Next. One line in `docs/findings.md`.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, the `tx_side` masks, the UI and key code (`ui-fix` is changing them). Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then `p=$(pgrep -n -f 'job-checks.sh \.')` and wait on it in one call (`timeout 590 tail --pid=$p -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid. Warnings within `tools/warnings-baseline`, or the report names each new one.

## Done when

Branch `rx-fix` pushed in both repositories with the checks passing. Hand back at most 8 lines.
