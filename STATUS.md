# pmr171-open-source status

Read at the start of every session, so keep it under about 2,500 words. Sessions read Session handoff, Pick up here and Waiting on me; other sections only when a task needs them.

## Session handoff (permanent: keep this section, add to it, never drop a step without me)

Every session, before anything else:

1. Pull the guides (`CORE.md` and this project's `CLAUDE.md` are loaded already). Read this file's Session handoff, Pick up here and Waiting on me, nothing more; read other sections and guides only when a task needs them.
2. Check the decision index (`ORG.md` §3) and fold anything new into this file. Then move the date below.
3. Pull requests: none; job branches merge locally (`CLAUDE.md`, Merges).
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

My last message: about 19:07 UTC 27 Nov 2026 (15:07 Halifax), "before we go all over the place. provide me with your roadmap for this project". Answered with `docs/roadmap.md` (branch `roadmap`, Waiting on me 3). Before it: the radio is unplugged from the ST-Link.

- State: handoff steps 1 and 2 done (`master` `31195a1`). Both repositories private on GitHub and pushed: `master` here, `pmr171` (`b5cfb621`, full history) in the fork. `CLAUDE.md` rebuilt from the guides (`5affdeb`). pytest installed: 18 pass in `pmr171/`.
- Manual: none written for 3.7.7 that I could find. Newest is User Manual V2.1 (Jan 2026, `~/Work/pmr171-re/vendor/`); firmware V3.7.7 (July 2026) and its network remote guide are in `~/Work/pmr171-re/vendor/passion-radio-2026-11-27/`, local only. The stock image on hand reports V3.7.6.
- Done: `stock-features` merged at `397ce66`: `docs/stock-firmware.md` (64 settings, 27 with a UHSDR match). The stock image is itself a UHSDR build (`UHSDR-ForQ900-H7-V6-171`).
- Done: `bsp-flash` merged, `master` `231778c`, fork `pmr171` `7f463a88` (report `docs/reports/bsp-flash.md`). `-DPMR171_BOARD`: app at `0x08020000` in sectors 1-9, config store in 10-11, one guard refuses any erase or write outside 10-13. Checks on the merge: `both` 5 and 40 warnings, fw text 560,132 (baseline); `firmware-pmr171` guard 59/0, layout ok; upstream ELF refused; firmware and pytest pass.
- Running: `pin-map` (`docs/briefs/pin-map.md`), pmr171-dev, Opus high, worktree `~/Work/pmr171-wt/pin-map`, this repo only: pin table from static analysis of the stock image, method checked on our own OVI40 build, TX-side pins marked for an SWD check, gap 7 if calls allow. If its report never lands: check the branch against the brief's Done when and restart from its last commit.
- Next: 1. Merge `pin-map`. 2. Display. 3. RF control: TX inside the filter and PA bound, opt-in TX and region lock settings. 4. First boot, with a tested restore from the stock backup.
- Open: does the stock bootloader check the app (CRC, header) before jumping to `0x08020000`? The manual and strings don't say (`docs/stock-firmware.md` §6, gap 7).

## Waiting on me

1. Where this project ranks in `PRIORITIES.md`. Default: rank 3, one agent at a time.
2. A read-only SWD run (the radio is unplugged from the ST-Link, 27 Nov 2026): radio on its battery running the stock firmware, ST-Link on `P6`; I read the GPIO and peripheral registers, no flash writes, no halt. Say OK and the hours it may run. Default: no device run; the pin map comes from static analysis of the stock image, slower and less certain.

3. The roadmap: `docs/roadmap.md` on branch `roadmap`, releases 0.1 boots, 0.2 receives, 0.3 transmits, 0.4 stock parity, 0.5 improvements, 1.0 public. Say OK or what to move. Default: I work in its order and merge it into `master` at your OK.
4. Board photos, next time the radio is open: both sides of the main board, close enough to read the chip markings, saved to `~/Work/pmr171-re/vendor/board-photos/` (local, never committed). Default: chips identified from the stock image only (roadmap item 2), slower and less certain.

## Decisions in force

- 27 Nov 2026, handoff: base on UHSDR, no region lock, no out-of-band check, no model lock; the untraced second TX interlock stays until it's understood. Superseded in part (27 Nov 2026, by the user's opt-in lock settings below).
- 27 Nov 2026, the user: "having the tx lock and region locks in the settings for people to turn on themselves". TX lock and region lock are settings, off by default, each user's own choice. TX is always bounded by what the filters and PA cover; that bound is not a setting. No model lock.
- 27 Nov 2026, the user: "we will emulate the functionality, and make heavy improvements" (of the stock firmware). Every stock feature gets a place in ours; `docs/stock-firmware.md` is the list.
- 27 Nov 2026, the user: both repositories private on GitHub ("create the git repos. but private").
- 27 Nov 2026, session: the UHSDR fork is its own repository (`uhsdr/`, branch `pmr171`); the fork's Makefile points at this repo's `firmware/` modules instead of copying them.

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

The one numbered list is `docs/roadmap.md` (on branch `roadmap` until the owner's OK). The 37 stock gaps are its item 23.

## Routines and reminders

None. Lives only in this session: the `pin-map` agent.

## Usage

Limits: the user, about 18:30 UTC 27 Nov 2026, "usage is good". Read as allowed; rank 3 keeps it to one agent at a time.

- 27 Nov 2026 18:37-18:50 UTC, bsp-flash (Opus high): 36 requests, 1.9M cache reads, 43k out, 0.50M price-weighted (`usage.py`).
- 27 Nov 2026 18:32-18:36 UTC, stock-features (Sonnet): 17 requests, 0.6M cache reads, 18k out, 0.24M price-weighted (`usage.py`).
- 27 Nov 2026 18:00-18:12 UTC, cat-glue: 46 requests, 2.9M cache reads, 45k out, 0.64M price-weighted (`usage.py`).
