# Working on pmr171-open-source

Follow `CORE.md` in `picocryptfan/claude-working-guide` in every session (on my PC it's loaded already), and read the other guides by section when a task needs them (CORE §7). GUIDE.md §7 says where they are on my PC and in a cloud session.

This file rides on every call of every session and agent: keep it under about 600 words. Rules needed only for one kind of task go in a doc this file points to. `docs/working.md` has the repositories, worktrees, merges, builds and tests.

- What it's for, in my words: "Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware family), based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default — no region lock, no out-of-band restriction, no model lock." (`OPEN-FIRMWARE-HANDOFF.md`, 27 Nov 2026), and, of the stock firmware, "we will emulate the functionality, and make heavy improvements." (27 Nov 2026). Done, in my words: "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software" (29 Nov 2026; the list is `docs/coverage.md`). Control, in my words: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application" (29 Nov 2026). Every plan, brief and feature idea is checked against these.
- TX lock is a setting, off by default, each user's own choice (the user, 27 Nov 2026). The TX range is a setting with three choices, in my words "regional, what's covered by the filters, and wide open" (30 Nov 2026): regional is the selected region's bands inside the filter bound, filters is what the filters and PA cover (the default), wide open skips that bound. The SWR trip and every other protection hold in all three.
- Other models: the firmware must stay flashable on the TBR-119 and Q900 later (the user, 28 Nov 2026). Anything that differs by model goes in tables keyed by the model id and board variant, as the receive filters do, never hard-coded to the PMR-171.
- Status file: `STATUS.md`, the one living hand-off between sessions.
- Commit identity: `trashphyer <trashphyer@pm.me>`, in both repositories and every branch and worktree. Set it with `git config` before the first commit.
- My time zone: `America/Halifax`. Every routine and every time in a reply uses it.

## This project's own rules

- Two private repositories (the user, 27 Nov 2026): this one, `picocryptfan/pmr171-open-source` (`master`), and the UHSDR fork `picocryptfan/pmr171-uhsdr` (`pmr171`) at `uhsdr/`, gitignored here. Making either public, a release or a tag needs my word (CORE §5.4, `LAUNCH.md`). The fork is GPLv3: any binary given to anyone else comes with its source.
- Never commit anything under `vendor/` or `swd/`, here or in `~/Work/pmr171-re`: stock firmware, manuals and SWD dumps are proprietary, and the dumps hold this unit's calibration. The stock flash backup is `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, local only (handoff, 27 Nov 2026). Docs describe the stock firmware in our own words, with no copied passages or images.
- Push each commit when it's made. Force-pushes, history rewrites, remote branch deletes and deletes of anything holding work: hand me the exact command; the permission check refuses them. Junk goes without asking (CORE §3.1).
- Stock features such as encryption and frequency hopping are kept and improved. No legal commentary in docs, briefs or replies: using them is the operator's call (the user, 27 Nov 2026).
- Docs: `docs/hardware-reference.md` (the hardware), `docs/stock-firmware.md` (what the stock firmware does), `docs/briefs/`, `docs/reports/`.
- Agents: the lean type `.claude/agents/pmr171-dev.md`, each job in its own worktree and branch, in the fork too when it changes it. Rank 1 (the user, 29 Nov 2026): agents as `RESOURCES.md` §2 allows, one at a time while the limits are unknown.
- Builds: one heavy build at a time (the machine is shared), started only through `tools/build-uhsdr.sh`.
- Device: the radio over SWD (ST-Link V2 on header `P6`, `openocd`). It runs on its own battery; never power it from the probe. No flash write without my OK in the thread and a tested restore from the stock backup. Our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM (it holds the unit's calibration). Device hours: 24/7, nights included, once I say it's set up (29 Nov 2026). Each TX key-up needs me there and my OK for it.
