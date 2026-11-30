# aprs-fix: APRS receive finished: no stuck queue, Mic-E, a station list

Agent: pmr171-dev, Opus high (link queue code on the radio). Call budget 40, hard: about 6 for reading, 22 for code and tests, 4 for builds, the last 8 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 12:29 UTC by the coordinator. Building lane, both repositories.

## Why

`aprs-rx` (`docs/reports/aprs-rx.md`) receives APRS as DECODER 5 and sends each frame as 0x98 PACKET. Its § Next: a frame bigger than a client's max payload waits in the queue for ever and blocks everything behind it; the web app doesn't parse Mic-E, which most mobile and handheld stations send; there's no list of who's been heard. The goal is every ham mode on the radio plus a phone or laptop, with no other software.

## Read only

- `docs/reports/aprs-rx.md` (30 lines), `docs/protocol.md` § 0x98 and the HELLO max payload.
- `firmware/oproto/`, `firmware/decrx/` (mode 5); the fork's `pmr171_dec_glue.c` and `pmr171_oproto_glue.c` (the record queue), open by function.
- `web/decoders.js`, `web/decoders-ui.js`, `web/test/aprs.test.js`.

## What to do

Worktree `~/Work/pmr171-wt/aprs-fix`, branch `aprs-fix` here from local `master` (`f03cee8` or later), the fork at its `uhsdr/` on branch `aprs-fix` from local `pmr171` (`d880471e` or later); the coordinator makes both and sets the identity.

1. **No stuck queue:** a PACKET record (or any queued record) bigger than the client's max payload is dropped for that client, counted, and the next record goes; a full link still waits as now. Host tests: a 64-byte client with a 200-byte frame then a short one gets the short one; the drop count reads back (in STATE or wherever counters live now: say where).
2. **Mic-E** in `web/decoders.js`: latitude, the message bits and N/S, E/W and the longitude offset from the destination field; longitude, speed and course from the info field; the symbol; the type byte and the common radio suffixes as text. Tests with frames you build from the APRS 1.0.1 spec's rules (made-up callsigns and places), including the ambiguity digits and a southern-western station.
3. **Station list** in the web app: one row per callsign-SSID, the last heard time, count, last position, last comment, the path of the last frame; sorted by last heard; distance and bearing from the user's grid when the station grid is set (ids 525-532, read at connect if the code reads it, else from a field in the page), never from the browser's location without the user asking. A clear button. Tests on the pure part.
4. **KISS:** don't build it. Say in the report, in five lines at most, how a KISS TNC could reach programs on a laptop (a second USB interface, a mode on the CDC port, or the web app forwarding to a local port) and which you'd pick.
5. **Report** `docs/reports/aprs-fix.md`, at most 40 lines: each item with its tests and commits, the warnings, what a device run would confirm, Next (beacon TX is a later job with a review).

## Leave alone

- No device calls. No TX: no beacon, no AFSK modulator. The TX check, `firmware/txpolicy`, the receive-only image's TX refusal.
- `gps` is running: it adds 0x99 and a GPS panel in the web app and touches `ui_configuration.h`, `pmr171_oproto_glue.c` (a new case) and `web/index.html`. `build-tidy` is in the fork's Makefile and `pmr171_vox_glue.[ch]`. Keep your changes to those files small and in their own places so the merges are simple. No new config ids.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; the web tests (`node --test web/test/`).
- `tools/build-uhsdr.sh firmware-pmr171` once, if the fork changed. Before it, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warnings stay at `tools/warnings-baseline`, or the report names each new one.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories. Keep `docs/reports/aprs-fix.md` current from your first commit (a Next line with the exact next step), pushed with your commits.

## Done when

Branch `aprs-fix` is pushed in both repositories with the checks passing. Hand back at most 10 lines.
