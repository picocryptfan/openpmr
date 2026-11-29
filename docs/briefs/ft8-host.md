# ft8-host: FT8 and FT4 on ft8_lib, the mode arena and the slot engine, host-tested

Agent: pmr171-dev, Opus high. Call budget 50, hard, host only: about 6 for the submodule and its host build, 5 for the mode arena, 16 for the slot engine, the decode list and the QSO sequencer, 8 for the decode table and the sizes, the last 15 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:57 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force (29 Nov 2026: outside libraries as pinned submodules). Roadmap 58 and 76, `docs/coverage.md` rows FT8 and FT4, `docs/reports/coverage-design.md` § Ten to build first (pick 2) and its RAM budget.

## Why

FT8 is the most used digital mode, and with it on the radio the operator needs no WSJT-X. ft8_lib (MIT) decodes and encodes FT8 and FT4 in plain C and already runs on small boards. This job brings it in as the owner allowed, builds our own slot engine and QSO sequencer around it, and measures what it needs, so the fork glue can follow.

## Read only

- `docs/reports/coverage-design.md` (the RAM budget and the arena), `docs/roadmap.md` 58 and 76, `docs/working.md` § Repositories (the submodule rule), `docs/reports/aprs-modem.md` (how UHSDR's audio reaches a modem, the rate).
- `firmware/packet/` and `firmware/scan/` for the module and test style; `firmware/Makefile`.
- ft8_lib itself once it is in: its README, licence and the API it exposes (open by function).

## What to change

Worktree `~/Work/pmr171-wt/ft8-host`, branch `ft8-host` (the coordinator makes it and sets the commit identity). No fork changes.

1. ft8_lib as a git submodule at `firmware/third_party/ft8_lib` from its upstream repository (kgoba/ft8_lib on GitHub), pinned to its newest release tag, or, with no tags, to a named commit with the reason in the report; check its licence file says MIT and keep it. Built from source by our Makefile on the host and for the M7 size check; nothing of it copied into our files, and no change inside the submodule (a patch it needs goes in the report, not the tree).
2. `firmware/arena/` (new, portable C11): the mode arena (roadmap 76), one fixed region of a set size, one owner at a time, claim and release, a guard word at each end checked on release, a mode's working set laid out inside with no allocation. Host test: claim, a second claim refused, release, a guard overwrite caught.
3. `firmware/ft8/` (new, portable C11, no allocation, its working set in the arena): the slot engine (FT8's 15 s and FT4's 7.5 s slots on UTC, a clock offset as a setting fed later by GPS or the web app's time, the decode at the slot's end, a send at the start of the chosen even or odd slot), the audio feed at the rate UHSDR gives brought to 12 kHz, the decode list (call, grid, report, SNR, audio offset, slot time), and the QSO sequencer (CQ, answer, report, R-report, RR73, 73, with retries, a give-up count and a stop). A send is samples for the TX path: the module never keys anything itself, and the glue goes through the TX check.
4. Host tests: slots made with ft8_lib's encoder carrying several signals at stepped SNR and audio offsets in white noise, decoded counts as a table in the report (FT8 and FT4); the sequencer through a whole QSO from each side, a missed reply and its retry, the give-up; a slot boundary at clock offsets either side of zero. The sizes: code on M7 -Os (ours and ft8_lib's apart), the arena high-water for FT8 and FT4 against coverage-design's estimates (175 and 80 KiB) and the 256 KiB plan, and the host's time per slot as a rough guide.
5. `docs/roadmap.md` 58 and 76 and the FT8 and FT4 coverage rows' notes point to the report.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. `firmware/oproto` and the protocol (the decode list's message is a later job: say in the report what it needs). The web app. The only download is the ft8_lib submodule; no other library or file. Copy no code or text from WSJT-X, Pocket FT8 or any other project into our files. Commit nothing from `vendor/` or `swd/`; never commit build files (`.d`, `.o`, anything a build writes).

## Checks

- `make -C firmware check test` with the new suites; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/` still passes.
- A fresh clone gets the submodule with `git submodule update --init` and `make -C firmware test` passes there: test it in a scratch clone in your job's tmp, then delete that clone by its full path.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin ft8-host` the first time). The submodule gets a commit of its own; docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/ft8-host.md` at your first commit and keep it current (items done with their commits, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/ft8-host.md` (at most 50 lines): commits, the submodule's tag or commit and licence, each item with its tests, the decode table, the sizes and the arena high-water, what the fork glue needs (where the audio comes from and at what rate, where the arena lives in RAM, the TX path, the screen's decode list), what the protocol needs for the web app's FT8 view, Next.

## After

The coordinator merges `ft8-host`, then writes the glue into the building lane and the web app's FT8 view into the trace lane.
