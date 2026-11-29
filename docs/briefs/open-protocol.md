# open-protocol: the spec of our one open protocol, its codec on the radio and in Python

Agent: pmr171-dev, Opus xhigh. Call budget 50, hard: about 14 for `docs/protocol.md`, 16 for `firmware/oproto` and its tests, 8 for the Python client and the shared vectors, the last 12 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:18 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 51 and 75 (`docs/roadmap.md`), `docs/link-plan.md`, `docs/reports/coverage-design.md` § Ten to build first (pick 1).

## Why

The owner's measure of done is every ham need met by this radio and a phone or laptop with no other software (`CLAUDE.md`). 24 rows of `docs/coverage.md` run on the radio plus our web app, and all of them ride on one open, versioned protocol over USB serial, Bluetooth SPP and the LAN (`docs/link-plan.md` § One open protocol). Nothing defines it yet. This job writes the spec and a host-tested codec on both ends, so the fork glue and the web app can be built against one tested definition.

## Read only

- `docs/link-plan.md` (all, 48 lines), `docs/reports/coverage-design.md` § 1 (the budget) and § Ten to build first, `docs/coverage.md` (rows whose route says "web app": search "web app"), `docs/reports/x6200-research.md` § 4-5 (TCI's ideas: listen-only clients, the radio asking before a network client transmits).
- `docs/reports/usb-glue.md` and `docs/reports/usb-trace.md` (one CDC port; packets sorted by their first two bytes, A5 A5 to the stock CAT; PTT over virtual RTS in UHSDR's FT-817 loop), `docs/reports/serial-glue.md` and `docs/reports/cat-fix.md` (`enum cat_iface`, `cat_ports`), `docs/reports/tx-protect.md` (the TX check every PTT goes through).
- `firmware/cat/` for the module and test style, `firmware/Makefile`, `pmr171/` (the package and its tests).

## What to change

Worktree `~/Work/pmr171-wt/open-protocol`, branch `open-protocol` here (the coordinator makes it and sets the commit identity). No fork changes.

1. `docs/protocol.md` (at most 150 lines, our own words): the frame (sync bytes that can't start a stock CAT packet, so both share the USB port; length, type, sequence, CRC, a maximum length), the version handshake and a capability list, and each message's byte layout: state get and set (frequency, mode, filter, power, the meters), PTT requests, the spectrum and waterfall push (the client sets the rate and the point count; how 512 points are reduced, with the reason), decoder text, memories and log transfer, audio frames for the LAN WebSocket, errors. Per link: the budget at 115200 on Bluetooth, USB full speed and the LAN, and flow control when a client is slow. TX safety, which no setting removes: every PTT request goes through the same TX check as the mic; a link PTT drops when its link sends nothing for a set time (a keep-alive, with the time and the reason); a client is listen-only until it has asked and the operator has accepted on the radio, as TCI does, or a pairing code set on the radio (pick one and say why). The RTS hazard: opening the serial port can raise RTS, which UHSDR's FT-817 loop takes as PTT; say what our firmware must do so opening the web app can never key the radio, as a rule for the glue job. Versioning: how an older client and a newer radio talk.
2. `firmware/oproto` (new, portable C11, no allocation, host-tested): the frame encoder and a byte-at-a-time decoder that resyncs after garbage, the CRC, the handshake, a dispatch over callbacks, the spectrum reducer at a client-set point count, and the link keep-alive timer as a pure function of the time. Host tests: each message type encoded and decoded both ways, a truncated frame, a bad CRC, a length past the maximum, an unknown type answered with an error, stock A5 A5 bytes passed by untouched, the keep-alive dropping PTT at its time and not before, the reducer at both ends of the point range.
3. `pmr171/`: a Python client codec with tests, and shared test vectors (one JSON file both test suites read), so the web app's codec can later test against the same file.
4. `docs/coverage.md`: rows 51 and 75's notes point to `docs/protocol.md`; nothing else changes.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`. No device, no `openocd`, no flashing. `firmware/txpolicy/`, `firmware/txprotect/` and `firmware/cat/` (read them, change nothing). The web app itself (a later job). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit; copy no text or code from TCI, OpenX6X00 or any other project.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin open-protocol` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/open-protocol.md` at your first commit and keep it current (items done with their commits, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/open-protocol.md` (at most 50 lines): commits, each item with its tests, the choices made and why (the sync bytes, the reducer, the keep-alive time, accept-on-radio or pairing code), the RTS rule for the glue job, the code size of `firmware/oproto` from `size` on its host object as a rough guide, questions for the owner, Next (the fork glue on USB, then the web app).

## After

The coordinator merges `open-protocol`, writes the glue and web app briefs from its report, then the next item in `STATUS.md` § Pick up here.
