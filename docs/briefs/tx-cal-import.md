# tx-cal-import: the stock's per-band forward and SWR trims and TX bias, read from the serial EEPROM

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 12 for `firmware/eepromcal` and its tests, 6 for the band lookup, 10 for the fork's storage and import, 8 for the meters and trip glue, the last 14 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:53 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/setup-trace-3.md` § Import table.

## Why

Our meters and SWR trip take every band's forward and SWR scale as x1 (`pmr171_meters_glue.c`: "the stock's setting is not traced"). The stock keeps a per-band forward trim (ids 499-509 and 527-531), a per-band SWR trim (45-55 and 496-498) and a per-band TX level, likely a PA bias (547-562), in the serial EEPROM: this unit's calibration (protect-trace-3, setup-trace-2 and -3). Without the trims, our power reading and the SWR trip that tx-protect built run on uncalibrated numbers. This job carries them over, read-only, before the job that drives TX.

## Read only

- `docs/reports/setup-trace-3.md` (all, about 40 lines: the import table, the band index `ts+0xab`), `docs/reports/eeprom-import.md` (the read-only import, the once-only flag), `docs/reports/adc-meters.md` (the power and SWR rules), `docs/reports/tx-protect.md` (where the trip reads the SWR), `docs/reports/tx-review.md` if it merged before you (its fixes in this glue come first and you build on them), and `docs/reports/setup-trace-4.md` if merged (the band edges behind `ts+0xab`, the trims' readers, which SWR the trip sees: where it answers, it overrides items 2 and 4's fallbacks).
- `firmware/eepromcal/` (the id table, `uhsdr_band_of_slot`, the clamps, the flagged count) and `firmware/meters/` (`meters_power`'s `fwd_scale`), with their tests.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_eepromcal_glue.c`, `pmr171_meters_glue.c`, `pmr171_txprotect_glue.c`, `ui_configuration.[ch]` (how the jobs since usb-glue added ids at the end) and the config store's variable limit, open by function.

## What to change

Worktree `~/Work/pmr171-wt/tx-cal-import`, branch `tx-cal-import` here, the fork at its `uhsdr/` on branch `tx-cal-import` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/eepromcal`: extract the three groups into a per-band table (16 forward, 14 SWR, 16 bias slots, in the order setup-trace-3 gives), each clamped to its range (trims 0-200, bias 0-100); a value outside it takes the default and counts in the flagged count, as the existing import does. Leave 563-578 out. Host tests from made-up images: each group's slots in order, a value at each range end, one past it, an image that fails the check giving the defaults.
2. `firmware/eepromcal` or a small new module: the slot for a frequency, from the stock's band index. Find the band edges behind `ts+0xab` in the reports (search "band index", "0xab"); if no report gives them, use UHSDR's band with the slot mapping eepromcal already uses, and say so. The table keyed by model id and board variant; TBR-119 and Q900 rows unknown, giving x1 and no bias. Host test: a frequency inside each slot, the band edges, a frequency in no band giving x1.
3. Fork, storage: new config ids at the end, after the last id at your base (no existing id or default changes), filled once by the import under the existing once-only flag, so a later EEPROM fault leaves them as imported. When never imported, the trims are 100 (x1, today's behaviour), not the stock's defaults; the report names the stock's. If the store's variable limit has no room for 46 ids, hold them in a RAM table filled at each start-up by the same read-only read, and say which you chose. Menu entries in a PMR-171 calibration group only if it costs a few calls; say if not.
4. Fork, meters and trip: the band's forward trim goes in as `fwd_scale` in place of 100 (check that `fwd_scale` scales watts the way the stock's trim does: W x v/100); the SWR trim scales the SWR (SWR x v/100, never below 1). Find in the reports whether the stock's trip and meter see the trimmed SWR, and do the same; if no report says, trip on the larger of the two and say so. setup-trace-4 (merged) says the stock's trip and meter see the trimmed SWR, which only ever lowers it, and only when an untraced flag `ts+0x143` is set: until that flag is traced, ours trips on the untrimmed SWR (the larger, the safer) and the meter shows the trimmed one; use its band tables for item 2. Host test where the logic is in `firmware/`: a trim of 50, 100 and 200 on a known reading.
5. The bias (547-562): held and readable for the job that drives TX, never written to the DAC here. A host-tested getter giving the DAC1 channel and value for a band (2 x value, channel 2 on VHF/UHF, channel 1 on HF, capped as setup-trace-3 gives), keyed by model id and board variant. Nothing in the fork calls it.
6. `docs/stock-firmware.md`: the rows for these ids say what ours does with them.

## Leave alone

No device, no `openocd`, no flashing. No DAC, PB1 or PA9 writes; `firmware/txpolicy/` and every TX-drive bit. The serial EEPROM is only read, through the import's existing path: no new write path, no change to `softi2c`'s refusals. The config store code, sectors 0, 14 and 15. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit in tests, docs or messages.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM (both checks and the tail test) and full pin checks with no more warnings than at the merge base (37), each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tx-cal-import` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/tx-cal-import.md` at your first commit and keep it current (items done with their commits, the new ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/tx-cal-import.md` (at most 50 lines): commits in both repositories, each item with its tests, the new ids or the RAM table, the band lookup's source, which SWR the trip sees, the stock's defaults against ours, the warnings, what a device run would confirm (the import flag set once, the forward reading on a known load per band matches the stock's within its display step, the SWR trip on a known mismatch, the EEPROM's bytes unchanged before and after), Next.

## After

The coordinator merges `tx-cal-import` (fork first), then the next item in `STATUS.md` § Pick up here. The job that drives TX takes the bias getter.
