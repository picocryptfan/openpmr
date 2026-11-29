# Working on pmr171-open-source

Follow `CORE.md` in `picocryptfan/claude-working-guide` in every session (on my PC it's loaded already), and read the other guides by section when a task needs them (CORE §7). GUIDE.md §7 says where they are on my PC and in a cloud session.

This file rides on every call of every session and agent: keep it under about 600 words. Rules needed only for one kind of task go in a doc this file points to.

- What it's for, in my words: "Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware family), based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default — no region lock, no out-of-band restriction, no model lock." (`OPEN-FIRMWARE-HANDOFF.md`, 27 Nov 2026), and, of the stock firmware, "we will emulate the functionality, and make heavy improvements." (27 Nov 2026). Every plan, brief and feature idea is checked against it.
- TX lock and region lock are settings, off by default, each user's own choice (the user, 27 Nov 2026). TX always stays inside what the filters and PA cover; that bound is not a setting.
- Other models: the firmware must stay flashable on the TBR-119 and Q900 later (the user, 28 Nov 2026). Anything that differs by model goes in tables keyed by the model id and board variant, as the receive filters do, never hard-coded to the PMR-171.
- Status file: `STATUS.md`, the one living hand-off between sessions.
- Commit identity: `trashphyer <trashphyer@pm.me>`, in both repositories and every branch and worktree. Set it with `git config` before the first commit.
- My time zone: `America/Halifax`. Every routine and every time in a reply uses it.

## This project's own rules

- Repositories, both private on GitHub (the user, 27 Nov 2026: "create the git repos. but private"):
  - `picocryptfan/pmr171-open-source`, this one, default branch `master`: docs, the portable `firmware/` modules, the host library `pmr171/`, tools.
  - `picocryptfan/pmr171-uhsdr`, checked out at `uhsdr/` and gitignored here: the UHSDR fork, default branch `pmr171`, from upstream `active-devel` `dcbebe5f` (2.12.2, the stock firmware's base). Its remote `upstream` (df8oe/UHSDR) is for fetching only.
- Making either repository public, a release or a tag needs my word (CORE §5.4, `LAUNCH.md`). The fork is GPLv3: any binary given to anyone else comes with its source.
- Never commit anything under `vendor/` or `swd/`, here or in `~/Work/pmr171-re`: stock firmware, manuals and SWD dumps are proprietary, and the dumps hold this unit's calibration. The stock flash backup is `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, local only (handoff, 27 Nov 2026). Docs describe the stock firmware in our own words, with no copied passages or images.
- Push each commit when it's made. Force-pushes, history rewrites and branch deletes: hand me the exact command; the permission check refuses them.
- Stock features such as encryption and frequency hopping are kept and improved. No legal commentary in docs, briefs or replies: using them is the operator's call (the user, 27 Nov 2026).
- Docs: `docs/hardware-reference.md` (the hardware), `docs/stock-firmware.md` (what the stock firmware does), `docs/briefs/`, `docs/reports/`.
- Agents: the lean type `.claude/agents/pmr171-dev.md`. Rank 1 (the user, 29 Nov 2026): agents as `RESOURCES.md` §2 allows, one at a time while the limits are unknown. Each job gets its own worktree and a branch named after it, in the fork too when it changes the fork:
  - `git worktree add ~/Work/pmr171-wt/<job> -b <job> origin/master`
  - `git -C uhsdr worktree add ~/Work/pmr171-wt/<job>/uhsdr -b <job> origin/pmr171`
- Merges: the coordinator merges job branches with merge commits, into `master` here and `pmr171` in the fork (CORE §3.4).
- Builds and tests: `tools/build-uhsdr.sh [bootloader|firmware|both|firmware-pmr171]` (summary only, logs in `build/`); `make -C firmware check test`; `python -m pytest -q` in `pmr171/`. One heavy build at a time (the machine is shared): `tools/build-uhsdr.sh` waits for load, memory and our other builds, then builds at low priority; any other heavy job checks the same first.
- Device: the radio over SWD (ST-Link V2 on header `P6`, `openocd`). It runs on its own battery; never power it from the probe. No flash write without my OK in the thread and a tested restore from the stock backup. Our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM (it holds the unit's calibration). Device hours aren't set yet: ask before any device run.
