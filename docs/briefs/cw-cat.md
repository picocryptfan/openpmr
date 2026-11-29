# cw-cat: the CW panel's settings, and the CAT commands bw-cat-trace read

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 8 for the CW settings, 6 for the decoder and practice fields, 14 for `firmware/cat` (0x2E order, 0x2F-0x37 clamps, d17), 10 for 0x28, 0x2C and 0x55-0x64 in the glue, 2 for the doc, the last 20 for the builds, the checks and the report. Written 29 Nov 2026 18:10 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17, 27 and 36 (`docs/roadmap.md`).

## Why

bw-cat-trace read the stock's CW_SET panel as CAT 0x2F-0x37, the 30 settings 0x2E reads back, the power commands 0x28 and 0x2C, and 0x55-0x64, which get and set per-band calibration values (`docs/reports/bw-cat-trace.md` § 3, § 4, § 5a items 2-4, § 5b, taken whole); spectrum-trace checks what 0x2C compares and whether the stock saves what 0x55-0x64 set (`docs/reports/spectrum-trace.md`). UHSDR has a keyer, a sidetone, a CW decoder and per-band power calibration already; this job puts the stock's commands and ranges on them.

## Read only

- `docs/reports/bw-cat-trace.md` (all, 61 lines), `docs/reports/spectrum-trace.md` (0x2C; it didn't reach the 0x55-0x64 save, so item 5's rule stands), `docs/reports/rx-config.md` (what it did to the glue's `set_level` and `firmware/rxpanel`).
- `firmware/cat/` (`cat_dispatch.h` whole; the level, 0x0B and 0x2E handlers by function) and its tests; `firmware/rxpanel/`; `firmware/txpolicy/` (the check every TX request goes through).
- Fork, branch `pmr171`: `mchf-eclipse/drivers/pmr171/pmr171_cat_glue.[ch]`; UHSDR's keyer, sidetone, CW RX delay and CW decoder settings, its power levels and per-band power calibration (open by function).

## What to change

Worktree `~/Work/pmr171-wt/cw-cat`, branch `cw-cat` here, the fork at its `uhsdr/` on branch `cw-cat` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/rxpanel` (or a CW table beside it, as rx-config shaped it): the CW panel's controls with the stock's ranges and steps (KEY MODE AUTO-L, AUTO-R, KEY; sidetone frequency 400-2000 Hz step 10; sidetone gain 0-15; speed 5-48; TX-to-RX delay 0-50; decoder on/off and threshold 1-50; practice on/off) and each CAT command's clamp (0x2F 0-2, 0x30 0-15, 0x33 d0 + 1 in 1-5, 0x34 and 0x36 0-1, 0x35 5-48, 0x37 1-50). Host tests: each edge and clamp.
2. Fork, the glue: those levels on UHSDR's keyer mode and paddle reverse, sidetone frequency and gain, keyer speed, CW RX delay and the CW decoder's settings; practice a new saved setting (new config value id at the end of the list), its meaning from bw-cat-trace or, if unknown, stored and reported only. `fill_params` gives 0x2E's 30 bytes in the stock's order, key mode reported as the stock does (0x2F's 0/1/2 read back as 1/2/0).
3. `firmware/cat`: the 0x2E byte order documented beside `fill_params`, a test filling each position; 0x0B d17 truncated (mV / 100) as the stock does, its test.
4. Fork, the glue, TX-side and bounded: 0x28 sets UHSDR's power level by the stock's scale (d0 / 10 to 0-10, or d0 / 5 to 0-20 by range), mapped onto UHSDR's own levels only, never past what UHSDR allows today; 0x2C as the stock does (spectrum-trace, medium): when d0 equals the current power range, the range steps to the next one, wrapping, and any other d0 changes nothing; echoed either way. Power over CAT never keys TX and never moves the TX bound.
5. Fork, the glue: 0x55-0x64 get and set on UHSDR's per-band calibration values by bw-cat-trace's id map. A set changes the value in RAM, clamped to the range UHSDR's own calibration menu allows; it is saved only the way UHSDR saves its settings (never a write from the CAT handler, never the serial EEPROM, never sectors 0, 14 or 15). The stock's CAT handler never saves either; the value reaches its EEPROM at the next settings save from the menu or at power-off (`docs/reports/start-trace.md`, medium). Host test in `firmware/cat`: get and set reply layout per id.
6. `docs/stock-firmware.md` is the trace jobs'; here only the report.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/`: every TX request still goes through it; no new TX path; PTT over CAT stays on `set_ptt`. The config store code, sectors 0, 14 and 15 and the serial EEPROM. `pmr171/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4 and links nothing new. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin cw-cat` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cw-cat.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/cw-cat.md` (at most 50 lines): commits in both repositories, each item with its tests, the new config id, the warnings, what a device run would confirm (each 0x2F-0x37 set reads back in 0x2E; 0x28 moves the power level and nothing else; a 0x55-0x64 set survives only a UHSDR save), Next.

## After

The coordinator merges `cw-cat` (fork first), then the next item in `STATUS.md` § Pick up here.
