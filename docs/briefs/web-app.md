# web-app: the first web app, on Web Serial, with a demo radio, tested on the host

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 10 for the codec and its tests, 10 for the link and the demo radio, 16 for the page, the last 14 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:43 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 51 and 75, `docs/protocol.md`, `docs/link-plan.md`, `docs/reports/coverage-design.md` § Ten to build first (pick 1).

## Why

24 coverage rows run on the radio plus our web app, with no other software (the owner's measure, `CLAUDE.md`). `open-protocol` gave the spec and shared test vectors; the radio side is the building job `oproto-usb`. This job makes the page itself, tested on the host against the same vectors and a demo radio, so it works the day the radio side lands, and the owner can open it now with no radio.

## Read only

- `docs/protocol.md` (all), `docs/link-plan.md` (all, 48 lines: where the page comes from, per platform), `docs/reports/open-protocol.md` § Choices and § RTS rule, `firmware/oproto/vectors.json`, `pmr171/pmr171/oproto.py` (the Python codec, for the same shape).
- `~/claude-guides/claude-style-guide/STYLE.md` in full before designing the page (the owner's rule for anything designed).

## What to change

Worktree `~/Work/pmr171-wt/web-app`, branch `web-app` (the coordinator makes it and sets the commit identity). New folder `web/`. No fork changes, no firmware changes.

1. `web/oproto.js`: the codec, a classic script that also loads in Node (no ES module imports between files: browsers block them on `file://`), and `web/test/` on Node's built-in test runner (`node --test`), reading `firmware/oproto/vectors.json`: every good vector both ways, every bad one refused, the keep-alive scheduler's repeats and its stop.
2. The link: Web Serial connect, open, line signals set as the RTS rule needs, HELLO and the capability check, the keep-alive while PTT is held, a clean close; and a demo radio in JS that answers per the spec and streams a made-up spectrum, behind the same interface, so the page runs with no radio. A Node test drives a whole session against the demo radio: HELLO, a state get and set, a spectrum at two point counts, a PTT refused while listen-only, accepted after the demo's accept, dropped by the keep-alive.
3. `web/index.html`: one page with no build step and no outside requests (no CDN, no fonts from the web), so it works from disk and later from the radio's LAN page. Frequency, mode, filter and power, the meters, spectrum and waterfall on a canvas, the "waiting for the radio to accept" and listen-only states shown plainly, a PTT button held down to transmit that lets go on release, on leaving the tab and on disconnect. Keys for the main actions; light and dark; usable at phone width. Where Web Serial is missing (Safari, iOS, Firefox on Android), say so and offer the demo.
4. `web/README.md`: how to open it from disk in desktop Chrome, Edge or Firefox, the demo, and what needs our firmware on the radio. `docs/link-plan.md` § The `file://` test points to it.

## Leave alone

`firmware/`, the fork, every build. No outside libraries or downloads; nothing published or hosted (public needs the owner's word, `LAUNCH.md`). Audio, the digital modes and the LAN page (later jobs). Copy no code or text from other projects.

## Checks

- `node --test web/test/`, `make -C firmware check test`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin web-app` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/web-app.md` at your first commit and keep it current (items done with their commits, a Next line). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/web-app.md` (at most 50 lines): commits, each item with its tests, the page's size, what the owner can try now (open from disk, the demo) and in what browser, what needs `oproto-usb` on the radio, Next.

## After

The coordinator merges `web-app`, asks the owner to open the demo, then the next item in `STATUS.md` § Pick up here.
