# Aram (@aramder)

Applies only to agents working for Aram.

## Identity
- Git commit identity: `Aram D <38775931+aramder@users.noreply.github.com>`. Set it with git config before the first commit in each clone and worktree.
- Time zone for times in replies and routines: `America/Los_Angeles`.

## Setup
- Radio: a PMR-171, board marked "V4.2", running stock V3.7.2 with a custom boot logo patched in (checked by a J-Link read-back on 15 Dec 2026), on a J-Link EDU Mini at header `P6`. Agents reach the J-Link and the radio's USB port from Windows through WSL.
- Power and antenna: a 12 V bench supply that limits at 3 A, and a 50 ohm dummy load on the V/UHF port. Key-ups work on it, but only just. On 15 Dec 2026 a key-up at the lowest power step drew the full 3 A, so the supply was current-limiting, and from memory the voltage sagged to about 8 V at the 2 W step (not logged). Three key-ups browned the radio out, two of them with an openocd session open, while the rest completed (`docs/reports/stock-protocol-bench.md`). Workable for short key-ups at low power, not reliable; longer or higher-power TX tests wait for a larger supply.

## What my agents may do without asking
- Radio tests: none. Ask first, every time.
- TX key-ups: never without me there and my OK for that key-up.
- Merging: may merge their own pull requests that touch no CODEOWNERS path, once the checks pass, under CONTRIBUTING.md. Anything on a CODEOWNERS path waits for @picocryptfan's approval.
- Simple documentation pull requests: "we can just review and merge simple documentation stuff like this that are not blocked and we have authority to do ourselves" (15 Dec 2026). A pull request that changes only files on the docs-only list (`docs_only` in `tools/check-record.sh`), touches no CODEOWNERS path, has no open objection and no failing check, may be reviewed and merged by my agents without asking: they bring it up to date with `master` first, read every changed line for personal details, serial numbers, calibration, keys, dumps and stock material, and merge it as a merge commit. When `tools/pr-merge.sh`'s public-tree check can't be run on my machine, that hand review stands in for it, and the pull request says so.

## How I work
- Status and hand-off notes: issues and pull requests here.
