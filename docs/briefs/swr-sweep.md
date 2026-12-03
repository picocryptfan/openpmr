# swr-sweep: the SWR sweep and its live mode, built and host-tested, refused in the receive image

Agent: pmr171-dev, Opus high (TX keying and its protections). Call budget 44, hard: about 8 for reading, 24 for the code, tests and scenes, 6 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 3 Dec 2026 00:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/swr-sweep`, branch `swr-sweep` in main and in the fork (`uhsdr/`), from master 3317bff and fork 96ead058. Read `docs/roadmap.md` item 26 (line 62), `docs/reports/tx-protect.md` line 21 (the scan flag: "the glue never sets the flag yet; the scan job will"), `docs/reports/settings-trace-2.md` §3 (the stock's VSWR scan, lines 34-38) and the check order in `docs/reports/tx-policy.md`. Then search, don't read whole files: the VSWR section of the fork's `pmr171_uiapps_glue.c` (about lines 380-470, `draw_swr`, "No sweep run"), `pmr171_txprotect_glue.c`, how a TX request passes `firmware/txpolicy/` and where `PMR171_RX_ONLY` refuses it, UHSDR's SWR reading (`swrm`, `SWR_MIN_CALC_POWER` in `ui_driver.h`, the forward and reflected ADC reads), the lowest power step, and in `docs/screen-mockup.html` `vSwr` and `swrAt` (about line 477) and the SWR view's keys.

## Why

Roadmap 26 and `docs/coverage.md`'s SWR row. The owner, 2 Dec 2026: "swr scan is done in real time? Like on a nano vna?": a live mode where the sweep repeats and the curve redraws while the antenna or tuner is adjusted.

## What to do

1. **Sweep engine on the host:** `firmware/swrsweep/` (C11) with `test/test_swrsweep.c`. A range (a band from the region's plan, or a start and end), points (the mockup's count by default, 256 at most), and for each point: set the frequency, wait a settle time (relays and synthesizer; a setting with a safe default), read forward and reflected over a dwell, work out SWR by UHSDR's formula, keep it. The best match (lowest SWR and its frequency) and the markers. Live mode: repeat until stopped. Stop at once on: the stop key, PTT, any protection trip other than SWR (temperature, battery, TOT), the TX policy refusing a point (hardware bound, TX lock, region), or a key-up past TOT (live mode included). Forward power under `SWR_MIN_CALC_POWER` marks the point unread, never a trip. Power: the lowest step, never more. By default the range stays inside one filter's span (the relays switch at its edges): a range that crosses is refused or split; say which and why. A test for each stop, a policy refusal at a middle point, the power cap, the best match, the markers, live repeat and its stop.
2. **Fork glue:** the SWR app's START and live keys key through the TX policy and txprotect the way PTT does, with txprotect's scan flag set only while the sweep is keyed (the SWR trip is off only then, as tx-protect designed; every other protection holds). In the receive image (`PMR171_RX_ONLY`) START is refused as now and the screen says so. The curve, markers, best match and live mode drawn as the mockup's `swr` view; mockup first if live mode or any text isn't in it yet.
3. **Panelsim scenes:** a finished sweep (curve, best match, marker), live mode running, and the receive image's refusal. No covers.
4. Only if calls remain: a sweep sent to the apps over the protocol and drawn in the web app. Otherwise Next.

## Leave alone

No device, no key-up of any kind, no USB serial port, no SWD. The TX policy's rules and txprotect's thresholds: use them, don't change them; if one needs a change, say why in Next. PTT's own path, the store's format (a saved sweep goes to Next unless it fits with no format change), sectors 0, 14, 15, the serial EEPROM, `tools/swd/`. Other jobs at the same time: hop-crypt (a design doc) and status-trim-4 (`STATUS.md` and `docs/status-archive.md`): don't touch those two files. Scratch files under `$CLAUDE_JOB_DIR/tmp/sw-*`. PNGs are never committed.

## Checks

By-name host tests any time (`test_swrsweep`, `test_txprotect`, `test_txpolicy`, `test_uiapps` and anything you touch). Panelsim, the mockup render, the ARM builds and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. Then panelsim `check.py` all scenes pass with no covers and no new fork warning; `node tools/mockup-shot.js` draws every scene with no script error; at the end, `tools/build-uhsdr.sh firmware-pmr171` (the TX image, so the keyed path compiles) and then `tools/build-uhsdr.sh firmware-pmr171-rx` with `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf`; `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/swr-sweep.md`, at most 25 lines: each item with commits and tests (by name, with counts); the stops as built; the power, settle and dwell defaults and where each gets measured; the filter-edge choice; the scenes; free flash bytes of the receive image; the device test for the owner (bands, what to watch, each key-up the owner's); Next. Branches pushed. Hand back at most 4 lines.
