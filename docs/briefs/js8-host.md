# js8-host: JS8 on the radio alone, its modem, messages and station list, host-tested

Agent: pmr171-dev, Opus high. Call budget 50, hard, host only: about 8 for the source check, 12 for the modem on the FT8 code, 12 for the messages, 6 for the station side, the last 12 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:24 UTC by the coordinator. Owner's word (29 Nov 2026), asked whether JS8 works with no phone or laptop: yes, as band activity, heartbeats and directed messages on the screen, typed with T9. Owner's decisions: `STATUS.md` § Decisions in force (outside libraries as pinned, unchanged submodules built from source). Roadmap 59, 84, 76; `docs/coverage.md` row JS8Call.

## Why

JS8 is FT8's modem with a chat layer: free text, directed messages, heartbeats, relays and an inbox. With `ft8-host`'s slot engine and arena in place, the radio can run it alone and the web app can show the full chat later. This job builds and tests it on the host, so the fork glue can follow the FT8 glue.

## Read only

- `docs/reports/ft8-host.md` (the submodule, the arena, the slot engine, the sizes), `firmware/ft8/`, `firmware/arena/`, `docs/reports/t9-text.md` (JS8's alphabet filter), `docs/working.md` § Repositories (the submodule rule), `docs/roadmap.md` 59.
- The upstream source of JS8 once it is in (item 1): open by file and function, only what the air format needs.

## What to change

Worktree `~/Work/pmr171-wt/js8-host`, branch `js8-host` (the coordinator makes it and sets the commit identity). No fork changes.

1. The source check. JS8's air format is defined by JS8Call's own source. Find its upstream repository, newest release tag and licence, and add it as a submodule at `firmware/third_party/js8call`, pinned, unchanged, as `ft8-host` did for ft8_lib. From it, state with the file and function: each submode's tone spacing, symbol rate, slot length, Costas arrays and start offset; the frame (its bits, type field, CRC and LDPC code, and where they differ from ft8_lib's); the frame kinds (heartbeat, directed, data, compound callsigns, first and last flags); the directed command table; the free-text compression and its dictionary. Tables we need (the dictionary, the commands) are generated at build time from the submodule's files into the build folder by a script of ours, never copied into our files or committed. If the licence or the layout makes that impossible, stop after this item and put the question in the report.
2. `firmware/js8/` (new, portable C11, no allocation, its working set in the arena): the modem for each submode, on ft8_lib's code where JS8's is the same and on the generated tables where it differs, run by `firmware/ft8`'s slot engine at JS8's slot lengths. Decode gives frames with SNR, audio offset and time; a send gives samples for the TX path. The module never keys anything: the glue goes through the TX check.
3. The messages: pack and unpack every frame kind, long messages split over frames and joined again, the directed commands, heartbeats, compound callsigns, the free-text compression both ways, and a check that the text uses only JS8's alphabet.
4. The station side on the radio alone, in fixed tables: band activity (call, grid, SNR, offset, last heard), heard heartbeats, and an inbox of directed messages to us with their time. Heartbeats and automatic replies (SNR, GRID, INFO, QUERY and the rest) are each a setting, off by default, because each one keys the radio with nobody at it; say JS8Call's own defaults beside ours. Relay and store and forward: build them if the calls allow, otherwise say what they need.
5. `docs/roadmap.md` 59 and the coverage row's note point to the report.

## Tests (host)

`make -C firmware test`: per submode, frames made by our encoder with several signals at stepped SNR and audio offsets in white noise, decoded counts as a table; if the submodule's own encoder builds on the host in a few calls, also decode its output as a cross-check, otherwise say what a test against JS8Call on a laptop would confirm. Each frame kind packed and unpacked; a long message over frames with one frame lost; the compression round trip; the alphabet check; heartbeats and automatic replies sending nothing while their settings are off; the tables full.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. `firmware/ft8` except a hook the slot engine needs for another slot length (with its test); `firmware/oproto` and the protocol (say what the web app's JS8 view needs). The web app. The only download is the JS8Call submodule; no change inside it or inside ft8_lib. Copy no code, text or word lists from JS8Call or any other project into our files. Commit nothing from `vendor/` or `swd/`; never commit build files (`.d`, `.o`, generated tables, anything a build writes).

## Checks

- `make -C firmware check test` with the new suites; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/` still passes.
- A fresh clone gets both submodules with `git submodule update --init` and `make -C firmware test` passes there: test it in a scratch clone in your job's tmp, then delete that clone by its full path.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin js8-host` the first time). The submodule gets a commit of its own; docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/js8-host.md` at your first commit and keep it current (items done with their commits, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/js8-host.md` (at most 50 lines): commits, the submodule's tag and licence, the air format's facts with their source file, each item with its tests, the decode table, code size on M7 -Os and the arena high-water per submode, the settings and their defaults, what the fork glue needs (the screen's activity list and inbox, T9 entry, the TX path, the clock), what the protocol needs for the web app's chat, Next.

## After

The coordinator merges `js8-host`, then writes the glue into the building lane after the FT8 glue, and the web app's JS8 chat into the trace lane.
