# link-tidy: one protocol version everywhere, the station at connect, counters a client can read

Agent: pmr171-dev, Opus high (protocol code on the radio and in the apps). Call budget 40, hard: about 6 for reading, 22 for code and tests, 4 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 13:10 UTC by the coordinator. Building lane, both repositories.

## Why

The protocol's version reads 1.1 in C and JS, 1.0 in Python, and 1.2 to 1.4 in places in `docs/protocol.md`, though DECODE, FT8, PACKET and GPS came after 1.1. The web app asks the user for the station grid although the radio stores it (ids 525-532). `aprs-fix` counts records too big for a client (`too_big` on `struct oproto_link`) but no client can read the count. The owner wants full control from a phone or laptop with no other software.

## Read only

- `docs/protocol.md` (the version section, § control, the caps line), `docs/reports/aprs-fix.md`, `docs/reports/gps.md` § Next, `docs/reports/settings-link.md` (how the web app reads a setting).
- `firmware/oproto/`, `pmr171/pmr171/oproto.py`, `web/oproto.js`, `web/app.js`, `web/ft8*.js`, `web/decoders-ui.js`, `web/README.md`, `web/test/`.

## What to do

Worktree `~/Work/pmr171-wt/link-tidy`, branch `link-tidy` here from local `master` (`MAIN_BASE` or later), the fork at its `uhsdr/` on branch `link-tidy` from local `pmr171` (`31519d48` or later); the coordinator makes both and sets the identity.

1. **One version:** 1.2, covering everything added since 1.1 (list it in the version section). C, Python, JS and the docs agree; a test in pytest reads `docs/protocol.md`'s title, `oproto.h` and `oproto.js` and fails when they differ. Remove the other version labels in the doc's rows (the caps bits already say what a radio has).
2. **Wrong side:** a radio-to-link message (0x97 FT8_TX and the like) sent to the radio gets 8 (`OPE_WRONG_SIDE`), not 1, in both images. Host test.
3. **The station at connect:** the web app reads the call, grid and the rest of ids 525-532 after HELLO through the settings read it already has, fills the FT8 panel and the APRS station list's grid from them, and keeps the page field only as a fallback when the read fails. Tests on the pure part.
4. **Counters:** `too_big` (and any other per-link drop counts) readable by a client, in an existing reply if one fits, else the smallest addition, inside 1.2. Codecs and a test in C, Python and JS.
5. **web/README.md** lists every `web/*.js` file with one line each.
6. **Report** `docs/reports/link-tidy.md`, at most 40 lines: each item with its tests and commits, the warnings, Next.

## Leave alone

- No device calls. No new config ids. The TX check, `firmware/txpolicy`, the receive-only image's TX refusal.
- `send-fixes` runs meanwhile: it changes `oproto_needs_control` in `oproto.c` and its tests, the FT8 glue and the TX policy glue in the fork. Keep out of those functions and files.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; the web tests (`node --test web/test/`; keep the vector counts in `web/test/oproto.test.js` right).
- `tools/build-uhsdr.sh firmware-pmr171` once, if `firmware/oproto` or the fork changed. Before it, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warnings stay at `tools/warnings-baseline`, or the report names each new one.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories. Keep `docs/reports/link-tidy.md` current from your first commit (a Next line with the exact next step), pushed with your commits.

## Done when

Branch `link-tidy` is pushed in both repositories with the checks passing. Hand back at most 10 lines.
