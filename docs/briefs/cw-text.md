# cw-text: typed CW, preset messages, QRSS and a Koch trainer, host-tested, with the web app's CW view

Agent: pmr171-dev, Opus high. Call budget 45, hard, host only: about 12 for the sender module and its tests, 5 for RTTY's encoder, 14 for the web app's CW view and trainer, the last 14 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:33 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 36-38, `docs/coverage.md` rows under "CW", `docs/reports/coverage-design.md` § Ten to build first (pick 3).

## Why

Five CW rows are met by the radio and our web app alone: typed CW with a send queue, preset messages, a QRSS beacon, a Koch trainer, and the decoder's text on the phone or laptop. UHSDR already has the keyer and the decoder (`cw-cat` put the stock's CW panel on them); what's missing is text turned into keying with exact timing, which can be written and tested on the host now and glued into the keyer later.

## Read only

- `docs/reports/cw-cat.md`, `docs/protocol.md` (TEXT 0x50, TEXT_SEND 0x51, ACCESS, the keep-alive §6), `docs/reports/web-app.md`, `docs/reports/scan-memories.md`, `web/README.md`, then `web/` itself (open by function).
- `firmware/rxpanel/cwpanel.h` (the CW ranges), `firmware/oproto/`, `firmware/Makefile`, `firmware/cat/` for the test style.
- `~/claude-guides/claude-style-guide/STYLE.md` in full before changing the page.
- Fork, branch `pmr171`, read only at `~/Work/pmr171-open-source/uhsdr`: how UHSDR's keyer is fed and timed (`cw_gen.c`, open by function), so the module's output fits it.

## What to change

Worktree `~/Work/pmr171-wt/cw-text`, branch `cw-text` (the coordinator makes it and sets the commit identity). No fork changes.

1. `firmware/cwtext/` (new, portable C11, no allocation): text to key-down and key-up events as a pure function of the time, at a set WPM with Farnsworth spacing, the ITU letters, figures and punctuation with the common prosigns, unknown characters skipped and counted. A send queue with append, cancel at once (key up within one tick) and a "sending" state. Preset messages with fields expanded when sent: callsign, grid, UTC time and a serial number that steps after each send. QRSS and DFCW timing (dot lengths from 1 to 120 s, DFCW as two tones with no gaps). A Koch lesson generator (the usual Koch character order, random groups of a set length for lesson n, seeded so tests repeat) and grading: sent text against copied text as a percentage per character. The module only gives key events: it never keys anything itself, and the glue feeds them through the keyer and the TX check.
2. RTTY's encoder: text to ITA2 with letters and figures shifts, unshift on space as a setting, for the RTTY preset messages. Host tests both ways against a decoder written in the test.
3. The web app: a CW view in `web/index.html` showing the decoder's TEXT as it arrives, a text box that sends with TEXT_SEND to the CW keyer, the queue shown with a clear button, preset message buttons with their fields filled from the page's settings, and a Koch trainer that runs in the browser with no radio (Web Audio sidetone, lessons and progress kept in the browser's storage, graded on typed copy). The demo radio echoes what it is sent as TEXT at the set speed. Sending needs control, as PTT does. A Node test drives a send, a clear, a preset with its fields, and a trainer lesson's grading.
4. `docs/roadmap.md` items 36-38 and the CW coverage rows' notes point to the report.

## Questions to answer in the report

TEXT_SEND has no cancel and no keep-alive of its own: say how the web app's clear and a dropped link should stop a long send (a new message type, or BYE and the link drop as today), and leave `docs/protocol.md` as it is.

## Tests (host)

`make -C firmware test` with the module's cases: each character's timing at two speeds and with Farnsworth, a prosign, an unknown character, cancel mid-character, the queue across messages, field expansion and the serial number, QRSS and DFCW at two dot lengths, the Koch generator repeating with its seed, grading. `node --test web/test/` with the CW session. `tools/web-smoke.js` still passes, with one CW check added.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. `firmware/oproto` and the protocol's layouts; `firmware/cat`. Copy no code or text from any other project; no outside libraries or downloads; nothing published. Commit nothing from `vendor/` or `swd/`, no values from this unit.

## Checks

- `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`, `node --test web/test/`, `timeout 120 node tools/web-smoke.js <out dir in your job's tmp>`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin cw-text` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cw-text.md` at your first commit and keep it current (items done with their commits, a Next line). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/cw-text.md` (at most 50 lines): commits, each item with its tests, the module's size and RAM on M7 -Os, the page's new size, what the owner can try now (the trainer with no radio, the CW view in the demo), the answer on stopping a send, what the fork glue needs (where the events feed UHSDR's keyer, a USB keyboard as the stock, the screen), Next.

## After

The coordinator merges `cw-text`, asks the owner to try the trainer, and writes the glue into the building lane.
