# Working on pmr171-open-source

Follow `CORE.md` in `picocryptfan/claude-working-guide` in every session (on my PC it's loaded already), and read the other guides by section when a task needs them (CORE §7). GUIDE.md §7 says where they are on my PC and in a cloud session.

This file rides on every call of every session and agent: keep it under about 600 words. Rules needed only for one kind of task go in a doc this file points to.

- What it's for: "Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware family), based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default — no region lock, no out-of-band restriction, no model lock." (`OPEN-FIRMWARE-HANDOFF.md`, 27 Nov 2026). Every plan, brief and feature idea is checked against it.
- Status file: `STATUS.md`. A session starts with its Session handoff, Pick up here and Waiting on me sections; it is the one living hand-off between sessions.
- Commit identity: `trashphyer <trashphyer@pm.me>`, in every repository and branch, `uhsdr/` and agents' worktrees included. Set it with `git config` before the first commit.
- My time zone: `America/Halifax`. Every routine and every time in a reply uses it.

## This project's own rules

- Never commit anything under `vendor/` or `swd/`: stock firmware images and SWD dumps are proprietary and hold this unit's own EEPROM data. The stock flash backup lives in `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, local only. (handoff, 27 Nov 2026)
- `git push` from inside a session is blocked by the auto-mode classifier for destructive actions: do the git work, hand me the exact command. (handoff, 27 Nov 2026)
- Two repositories. This one: docs, the portable modules (`firmware/cat`, `firmware/channel`), the host library (`pmr171/`), tools, briefs and reports. `uhsdr/`: the UHSDR fork, its own git repository, branch `pmr171` from upstream `active-devel` `dcbebe5f` (2.12.2, the stock firmware's base); gitignored here until it has a private remote, then a submodule. Neither has a remote yet (27 Nov 2026).
- Docs: `docs/hardware-reference.md` (the technical brief), `docs/briefs/`, `docs/reports/`. Agent type: `.claude/agents/pmr171-dev.md`.
- Builds: `tools/build-uhsdr.sh` (OVI40 H7, upstream CI flags, summary only, logs in `build/`); `make -C firmware check test` for the portable modules. One heavy build at a time.
- Device: the radio over SWD (ST-Link V2, header `P6`, `openocd`). It runs on its own battery; never power it from the probe. No flash write to the radio without my OK in the thread and a restore plan from the stock backup. Device hours not set yet: ask before any device run.
- Lanes: rank 3 project, so one agent at a time.
- Parked: the GPLv3 compliance letters track (handoff, 27 Nov 2026).
