# Aram (@aramder)

Applies only to agents working for Aram.

## Identity
- Git commit identity: `Aram D <38775931+aramder@users.noreply.github.com>`. Set it with git config before the first commit in each clone and worktree.
- Time zone for times in replies and routines: `America/Los_Angeles`.

## Setup
- Radio: a PMR-171, board marked "V4.2", running stock V3.7.2 with a custom boot logo patched in (checked by a J-Link read-back on 15 Dec 2026), on a J-Link EDU Mini at header `P6`. Agents reach the J-Link and the radio's USB port from Windows through WSL.
- The radio's image changes between sessions (the stock, a test release or a local build). Check which one is on it before relying on a result.
- Power: a bench supply rated 10 A, regulated at 12.0 V, that logs current over USB. On 17 Dec 2026 it held 12.0 V through key-ups drawing up to 2.8 A (#15). Those tests used a 5 A current limit with over-current protection at 6 A. The limits can change between sessions, so read them first. The brown-outs of 15 and 16 Dec 2026 (`docs/reports/stock-protocol-bench.md` and #15) were on an earlier 3 A supply.
- Load: a 50 W, 50 ohm dummy load on the HF port, SWR 1.02 to 1.04 from 1.5 to 31.5 MHz, measured on 17 Dec 2026. The V/UHF port has no load on it, so a VHF or UHF key-up needs one there first.
- Measuring power: an oscilloscope across a 50 ohm termination on HF, up to about 2.5 W so far. A 40 dB, 50 W attenuator (DC to 3 GHz) is on order, to measure higher power and V/UHF with a spectrum analyzer.
- The radio is power range 1, so its power steps don't compare one for one with a range 0 radio's.

## What my agents may do without asking
- Radio tests: none. Ask first, every time.
- TX key-ups: never without me there and my OK for that key-up.
- Merging: may merge their own pull requests that touch no CODEOWNERS path, once the checks pass, under CONTRIBUTING.md. Anything on a CODEOWNERS path waits for @picocryptfan's approval.
- Simple documentation pull requests: "we can just review and merge simple documentation stuff like this that are not blocked and we have authority to do ourselves" (15 Dec 2026). A pull request that changes only files on the docs-only list (`docs_only` in `tools/check-record.sh`), touches no CODEOWNERS path, has no open objection and no failing check, may be reviewed and merged by my agents without asking: they bring it up to date with `master` first, read every changed line for personal details, serial numbers, calibration, keys, dumps and stock material, and merge it as a merge commit. When `tools/pr-merge.sh`'s public-tree check can't be run on my machine, that hand review stands in for it, and the pull request says so.

## How I work
- Status and hand-off notes: issues and pull requests here.
