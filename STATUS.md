# pmr171-open-source status

Read at the start of every session, so keep it under about 2,500 words. Sessions read Session handoff, Pick up here and Waiting on me; other sections only when a task needs them.

## Session handoff (permanent: keep this section, add to it, never drop a step without me)

Every session, before anything else:

1. Pull the guides (`CORE.md` and this project's `CLAUDE.md` are loaded already). Read this file's Session handoff, Pick up here and Waiting on me, nothing more; read other sections and guides only when a task needs them.
2. Check the decision index (`ORG.md` §3) and fold anything new into this file. Then move the date below.
3. Pull requests: none yet (no remote).
4. Check what's running: agents, builds, and both repositories' branches (`git -C uhsdr log --oneline -3`).
5. Check the usage limits (`RESOURCES.md` §2) and add a line under Usage.
6. Tell me what's next and what's waiting on me.
7. At each status commit, keep the time of my last message in Pick up here.

At the end of a session: rewrite "Pick up here", update the queue and Waiting on me, keep this section, commit.

Lessons every session needs (one line each; add, don't remove):

- The stock app is linked at `0x08020000` behind Guohetec's own bootloader; upstream UHSDR H7 links at `0x08060000`. Anything flashed must match the bootloader actually on the radio.

Last pull request merged: none

Outside decisions read to: 27 Nov 2026

## Pick up here (27 Nov 2026)

My last message: about 17:50 UTC 27 Nov 2026 (13:50 Halifax), "read the handoff and go".

- State: handoff step 1 done. Upstream UHSDR 2.12.2 builds clean for OVI40 H7 with GCC 16.2 (`docs/reports/2026-11-27-uhsdr-h7-baseline.md`). Branch `bringup-h7` here; `uhsdr/` branch `pmr171` = upstream `dcbebe5f`, no own commits yet.
- Running: job `cat-glue` (`docs/briefs/cat-glue.md`), worker agent (pmr171-dev loads from the next session), Opus high. If its report never lands: check `git -C uhsdr log pmr171` and the brief's Done when, and restart from its last commit.
- Next: 1. Merge `cat-glue`. 2. Relink the firmware for `0x08020000` behind the stock bootloader (BSP job). 3. Pin map from the stock image and SWD reads. 4. Display driver. 5. RF control (band filters, PA), with TX gated by what the hardware covers.
- Open: the TX default for public builds (Waiting on me 3).

## Waiting on me

1. Create two empty private GitHub repositories (no README, licence or `.gitignore`): `pmr171-open-source` and `pmr171-uhsdr`. github.com → + → New repository → name → Private → Create. Then tell me; I'll add the remotes and hand you the push commands. Default: work stays local, backed up by a bundle at the end of each session.
2. Where this project ranks in `PRIORITIES.md`. Default: rank 3, one agent at a time.
3. TX default. Recommendation: no region or model lock in the code, TX gated only by what the filters and PA cover; for any public build, decide before release whether out-of-band TX is on out of the box or one setting away. Default: on by default for builds on this radio (the handoff's goal); no public release without asking.
4. Device hours for SWD runs (reads only, no flash writes without asking). Default: none until you name them.
5. A `/usage` reading. Default: one agent at a time.

## Decisions in force

- 27 Nov 2026, handoff: base on UHSDR, no region lock, no out-of-band check, no model lock; the untraced second TX interlock stays until it's understood.
- 27 Nov 2026, session: the UHSDR fork is its own repository (`uhsdr/`, branch `pmr171`); the fork's Makefile points at this repo's `firmware/` modules instead of copying them.

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

GPS and compass: confirm they're fitted before writing drivers. DMR once the vocoder module and its UART are found. Ethernet/LwIP, Bluetooth AT glue. Hardware tests over SWD.

## Routines and reminders

None. Lives only in this session: the `cat-glue` agent.

## Usage

Limits unknown (27 Nov 2026 17:53 UTC): no `/usage` reading yet.
