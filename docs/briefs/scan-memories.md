# scan-memories: a scan engine, memories over the link, and the web app's memory editor

Agent: pmr171-dev, Opus high. Call budget 45, hard, host only: about 12 for the scan engine and its tests, 6 for the memory mapping, 14 for the web app's memory page, the last 13 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:04 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 47, `docs/coverage.md` (search "scan" and "memor"), `docs/reports/coverage-design.md` § Ten to build first (pick 6).

## Why

The stock has no scanning at all (roadmap 47), and memories today can only be edited on the radio. A scan engine written as a pure module can be tested on the host now and glued into the fork later; memories over the open protocol let the web app list, edit, import and export them, which covers the programming software's job with no other software.

## Read only

- `docs/protocol.md` (the MEM messages 0x60-0x62 and the capability bits), `docs/reports/web-app.md`, `web/README.md`, then `web/` itself (open by function: the link, the demo radio, the page's layout).
- `firmware/channel/channel_manager.h` (the record) and `firmware/oproto/` (the codec), `firmware/Makefile`, `firmware/cat/` for the test style.
- `~/claude-guides/claude-style-guide/STYLE.md` in full before changing the page (the owner's rule for anything designed).
- Fork, branch `pmr171`, read only at `~/Work/pmr171-open-source/uhsdr`: how long a retune takes to settle (the synth and PLL drivers, `firmware/si5351` and `firmware/spipll` reports if they say), and where UHSDR reads its squelch state, so the engine's inputs fit the glue.

## What to change

Worktree `~/Work/pmr171-wt/scan-memories`, branch `scan-memories` (the coordinator makes it and sets the commit identity). No fork changes.

1. `firmware/scan/` (new, portable C11, no allocation): a scan engine as a pure function of the time, the squelch state and the operator's keys, giving the frequency and mode to tune. Memory scan (in use, not skipped), band scan (start, stop, step, wrapping at the ends), a priority channel checked every set interval with a short dwell, resume on carrier drop with a hang time, after a set time, or stop; a settle time after each retune before the squelch is trusted; a squelch flicker shorter than a set time ignored. Scanning never transmits: PTT stops it, and the engine has no TX output. Every time and step is a setting with a default; say each default and why.
2. The memory mapping: the protocol's MEM fields to and from `channel_manager`'s record, both ways, fields MEM doesn't carry kept as stored on a set, out-of-range values refused with the protocol's error. Host tests both ways.
3. The web app: a Memories view in `web/index.html` that reads all memories over the link, shows them in a table, edits one and writes it back, imports and exports CSV (our own column layout, and CHIRP's generic CSV columns on import), and marks rows that fail to import with the reason. The demo radio keeps memories so it all works with no radio. A Node test drives a read, an edit, an import of a CSV with a bad row, and an export round trip against the demo radio.
4. `docs/roadmap.md` item 47 and the coverage rows' notes point to the report. Repeater directory import from the Open Repeater list stays for a later job (its file format needs a web check).

## Tests (host)

`make -C firmware test` with the scan engine's cases: each mode, skip, the band ends, the priority interrupt and return, each resume rule at its time and not before, the settle time, a flicker ignored, PTT stopping the scan. `node --test web/test/` with the memory session. `tools/web-smoke.js` still passes, with one memories check added.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. `firmware/oproto` and `firmware/channel` except where the mapping needs a function added (no changes to their wire formats). The protocol's frame and message layouts: if MEM lacks a field the editor needs, say so in the report and leave the spec as it is. Copy no code or text from CHIRP or any other project; no outside libraries or downloads; nothing published. Commit nothing from `vendor/` or `swd/`, no values from this unit.

## Checks

- `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`, `node --test web/test/`, `timeout 120 node tools/web-smoke.js <out dir in your job's tmp>`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin scan-memories` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/scan-memories.md` at your first commit and keep it current (items done with their commits, a Next line). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/scan-memories.md` (at most 50 lines): commits, each item with its tests, the scan defaults and why, the engine's size and RAM on M7 -Os, the page's new size, what the owner can try now in the demo, what the fork glue needs (where the engine is called, its inputs, the screen), Next.

## After

The coordinator merges `scan-memories`, asks the owner to try the Memories view in the demo, and writes the glue into the building lane after the coverage picks before it.
