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

- Stock flash use (from the SWD backup): sector 0 bootloader, 1-9 app (`0x08020000`-`0x08133480`), 10-13 erased, 14-15 config and calibration (`0x081C0000` on). Our firmware never erases or writes sectors 0, 14 or 15.
- The stock app is linked at `0x08020000` behind Guohetec's own bootloader; upstream UHSDR H7 links at `0x08060000`. Anything flashed must match the bootloader actually on the radio.

Last pull request merged: none

Outside decisions read to: 27 Nov 2026

## Pick up here (27 Nov 2026)

My last message: about 18:24 UTC 27 Nov 2026 (14:24 Halifax), "ok how about having the tx lock and region locks in the settings for people to turn on themselves?" (answered yes: Decisions in force).

- State: handoff steps 1 and 2 done, merged to `master` at `31195a1`. Checks on the merge: firmware self-tests pass; upstream H7 build at the baseline (5 and 40 warnings); `firmware-pmr171` links, 0 errors. `uhsdr/` branch `pmr171` at `b5cfb621`, two commits on upstream `dcbebe5f`. Reports: `docs/reports/2026-11-27-uhsdr-h7-baseline.md`, `docs/reports/cat-glue.md`. No remote; bundles in `~/Work/backups/`.
- Running: job `bsp-flash` (`docs/briefs/bsp-flash.md`), pmr171-dev, Opus high, branch `bsp-flash` here and `pmr171` in `uhsdr/`. If its report never lands: check both branches against the brief's Done when and restart from the last commit.
- Next: 1. Merge `bsp-flash`. 2. Pin map: a read-only SWD dump of the GPIO and peripheral registers with the stock firmware running (Waiting on me 3); fallback, static analysis of the stock image. 3. Display driver. 4. RF control: TX bounded by what the filters and PA cover, plus the opt-in TX and region lock settings. 5. First boot on the radio, with a tested restore from the stock backup.
- Open: does the stock bootloader check the app (CRC, header) before jumping to `0x08020000`? Find out before the first boot.

## Waiting on me

1. Create two empty private GitHub repositories (no README, licence or `.gitignore`): `pmr171-open-source` and `pmr171-uhsdr`. github.com → + → New repository → name → Private → Create. Then tell me; I'll add the remotes and hand you the push commands. Default: work stays local, backed up by bundles in `~/Work/backups/` at the end of each session.
2. Where this project ranks in `PRIORITIES.md`. Default: rank 3, one agent at a time.
3. A read-only SWD run: radio on its battery running the stock firmware, ST-Link on `P6`; I read the GPIO and peripheral registers, no flash writes, no halt. Say OK and the hours it may run. Default: no device run.
4. A `/usage` reading. Default: one agent at a time.

## Decisions in force

- 27 Nov 2026, handoff: base on UHSDR, no region lock, no out-of-band check, no model lock; the untraced second TX interlock stays until it's understood. Superseded in part (27 Nov 2026, by the user's opt-in lock settings below).
- 27 Nov 2026, the user: "having the tx lock and region locks in the settings for people to turn on themselves". TX lock and region lock are settings, off by default, each user's own choice. TX is always bounded by what the filters and PA cover; that bound is not a setting. No model lock.
- 27 Nov 2026, session: the UHSDR fork is its own repository (`uhsdr/`, branch `pmr171`); the fork's Makefile points at this repo's `firmware/` modules instead of copying them.

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

GPS and compass: confirm they're fitted before writing drivers. DMR once the vocoder module and its UART are found. Ethernet/LwIP, Bluetooth AT glue. Hardware tests over SWD.

## Routines and reminders

None. Lives only in this session: the `bsp-flash` agent.

## Usage

Limits unknown (27 Nov 2026): no `/usage` reading yet.

- 27 Nov 2026 18:00-18:12 UTC, cat-glue: 46 requests, 2.9M cache reads, 45k out, 0.64M price-weighted (`usage.py`).
