# channels-web: the web app's Channels view over protocol 1.1, with its smoke check

Agent: pmr171-dev, Opus high. Call budget 30, hard, host only: about 4 for the reading, 14 for the view, 4 for the smoke check, the last 8 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:52 UTC by the coordinator. Owner's requests (29 Nov 2026): "make sure we have a channel programming built in"; full control of the radio and its settings from a phone or laptop. Roadmap 17, 47, 75.

## Why

`channels-proto` (master `4d25adc`) built the channel messages (protocol 1.1, ids 0x63-0x67 and 0x6C, capability bit 9), `web/channels.js` with the demo and the link, and the record corrections, but ran out of calls before the page: the old memories section still shows. This job puts the Channels view in the page.

## Read only

- `docs/reports/channels-proto.md` (all, its Next has the steps), `docs/protocol.md` § channels, `web/channels.js` and its test, `web/app.js` and `web/index.html` by the ids `mem-*` and `mf-*`, `tools/web-smoke.js`.

## What to change

Worktree `~/Work/pmr171-wt/channels-web`, branch `channels-web` (the coordinator makes it and sets the commit identity). No fork changes.

1. Replace the memories section with the Channels view over `OprotoChan`: a table read with `readAll`, edit in place, bulk set, move, insert, copy, clear, sort and filter, CSV and CHIRP import and export, backup and restore with its plan shown before anything is written. It works in the demo with no radio, and on a link that lacks capability bit 9 it says so and offers the CSV export only.
2. A channels check in `tools/web-smoke.js` beside the others: the view opens in the demo, an edit and a move show in the table, no console errors; blur the focus after its clicks.
3. `docs/roadmap.md` 47 points to the report.

## Leave alone

`firmware/`, the fork and every build, no `tools/build-uhsdr.sh`; no device. The protocol's layouts and `web/channels.js`' logic except a fix the view needs, with its test. Nothing published. Commit nothing from `vendor/` or `swd/`, no values from this unit.

## Checks

- `node --test web/test/`; `timeout 120 node tools/web-smoke.js <your tmp>/smoke`; `make -C firmware check test`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin channels-web` the first time). Docs in commits of their own.
- Running record: write `docs/reports/channels-web.md` at your first commit and keep it current, inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/channels-web.md` (at most 40 lines): commits, each item with its check, what a test on the radio over USB would show once the fork glue lands (`channels-ui` item 5), Next.
