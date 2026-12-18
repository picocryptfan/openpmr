# picocryptfan (@picocryptfan)

Applies only to agents working for @picocryptfan. These lines moved here from `CLAUDE.md` word for word (issue #3, 15 Dec 2026); "I", "me" and "my" are @picocryptfan.

## Identity
- Commit identity: `trashphyer <trashphyer@pm.me>`, in every branch and worktree. Set it with `git config` before the first commit. The merge commit GitHub makes when it merges a pull request carries the account's GitHub noreply address instead: that is how GitHub merges, not a wrong identity, and the branch's own commits keep the identity above. `tools/pr-merge.sh` prints both and names the merge commit as GitHub's.
- My time zone: `America/Halifax`. Every routine and every time in a reply uses it.

## Setup
- Device: the radio over SWD (ST-Link V2 on header `P6`, `openocd`). It runs on its own battery. The rule against powering it from the probe was for finding the pinout (30 Nov 2026: "the rule for powering was just so we didn't energize the wrong piece when we were trying to find the pinout"); the ST-Link's wiring stays as it is.
- There is no dummy load and never will be (5 Dec 2026): receive and TX tests use my antenna, HF through the ATU.
- The stock flash backup is `~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, local only (handoff, 27 Nov 2026). Never commit anything under `vendor/` or `swd/` in `~/Work/pmr171-re` either.
- Builds: one heavy build at a time (the machine is shared).

## What my agents may do without asking
- Radio tests are always allowed (15 Dec 2026: "You always have permission to run tests on the radio. Just not tx or changes to the firmware that cannot be recovered from. This is a standing rule already."): receive-only runs and installs the stock backup can undo need no further OK; TX keeps its own rule below. Device hours: 24/7, nights included, once I say it's set up (29 Nov 2026). Losing the test radio's settings is fine (8 Dec 2026: "I don't care about losing settings in a test environment").
- TX key-ups: each TX key-up needs me there and my OK for it. Except: the coordinator may key up itself at the lowest power possible (8 Dec 2026: "I'll allow you to test tx yourself on the lowest power possible to start"), telling me first so I can watch ("Get me when you key up and I'll watch"). With me at the radio watching, the coordinator may key any step of the testing list, and go on without an SWR reading at step 1 when I say so there (16 Dec 2026: "how about you run all the tests and ill watch incase anything goes wrong?", and "Yes" to both); `run.py tx-row --owner-watching` is that case, with `--swr-skip-owner` for the second.
- Releases: a release or a tag needs my word (CORE §5.4, `LAUNCH.md`). After the first public release (which needs my word), until stable: "push daily updates on the github after release until the project is stabilized" (3 Dec 2026), a standing OK; its conditions are in `docs/release-1-roadmap.md` § After release.
- Pushes: push each commit when it's made. Force-pushes, history rewrites, remote branch deletes and deletes of anything holding work: hand me the exact command; the permission check refuses them. Junk goes without asking (CORE §3.1).
- Merging: the coordinator merges pull requests with `tools/pr-merge.sh` (`docs/working.md`, Merges); a job agent stops at an open draft pull request and never merges.
- Approvals (15 Dec 2026, "for us only"): "when I need to approve something you will tell me. I will approve it here and you will run the command for me. You will include all approvals on my personal to do list so I never miss one when I ask you what I need to do or what we need to do". The coordinator runs `gh pr review <number> --approve` only for the pull request I approved in the session, and every approval waiting on me is listed in the status file's Waiting on me.

## How I work
- Follow `CORE.md` in `picocryptfan/claude-working-guide` in every session (on my PC it's loaded already), and read the other guides by section when a task needs them (CORE §7). GUIDE.md §7 says where they are on my PC and in a cloud session.
- Status file: `STATUS.md`, the one living hand-off between sessions.
- Agents: the lean type `.claude/agents/pmr171-dev.md`, each job in its own worktree and branch. Rank 1 (@picocryptfan, 29 Nov 2026): agents as `RESOURCES.md` §2 allows, more than one when it truly speeds the work, never when it doesn't (1 Dec 2026: "As long as you are being more productive do it. If its pointless don't"); builds still one at a time.
