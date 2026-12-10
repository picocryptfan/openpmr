# Working on the repositories

The detail behind `CLAUDE.md`'s repository, agent, merge and build rules: read it when a task needs it.

## Repositories

Both are private on GitHub (the user, 27 Nov 2026: "create the git repos. but private").

- `picocryptfan/openpmr`, default branch `master`: docs, the portable `firmware/` modules, the host library `pmr171/`, tools.
- `picocryptfan/pmr171-uhsdr`, checked out at `uhsdr/` and gitignored here: the UHSDR fork, default branch `pmr171`, from upstream `active-devel` `dcbebe5f` (2.12.2, the stock firmware's base). Its remote `upstream` (df8oe/UHSDR) is for fetching only.
- Outside libraries (the user, 29 Nov 2026): unchanged, as git submodules pinned to a release commit, their licences kept, built from source by us; never prebuilt binaries, and no other project's code copied into our own files.

## A job's worktrees

Each job gets its own worktree and a branch named after it, and a fork worktree at its `uhsdr/` whenever it builds, even when it doesn't change the fork: `tools/build-uhsdr.sh` builds from the worktree's own `uhsdr/`. `tools/wt-new.sh <job> [main base] [fork base]` does all five steps below in one call; use it rather than typing them (1 Dec 2026: three jobs were started without the last two, and one job's checks failed).

- `git worktree add ~/Work/pmr171-wt/<job> -b <job> origin/master`
- `git -C uhsdr worktree add ~/Work/pmr171-wt/<job>/uhsdr -b <job> origin/pmr171`
- In each, `git config user.name` and `git config user.email` set to the main checkout's own (`tools/wt-new.sh` copies them).
- `git -C ~/Work/pmr171-wt/<job> -c protocol.file.allow=always submodule update --init -q`: the FT8 and JS8 libraries under `firmware/third_party/` are submodules cloned from this checkout (without the `-c` git refuses the local path), and the builds and tests need them (30 Nov 2026: a job's build failed without them).
- Copy `build/uhsdr/fw-i40h7.elf` and `fw-i40h7-pmr171.elf` into the worktree's `build/uhsdr/`: the checks compare against them. The rx build's own ELF is `build/uhsdr/fw-i40h7-pmr171-rx.elf`; the layout check, `symbol` and `diag` run on that one, never on `fw-i40h7.elf` (upstream's).

Both repositories' `.git/hooks/commit-msg` run `tools/commit-msg-clean.sh`, which drops Co-Authored-By and Claude-Session trailers (agents are told by the harness to add them; the owner's rule is plain one-line messages). Reinstall it with the pre-push hook if a clone is made again.

Worktrees are removed only with the guides' `tools/wt-clean.sh`, once their branches are merged, never with `git worktree remove` by hand. Run it on both repositories with `STATUS.md` as a keep file, the fork first, then this one with `WT_COPIES='^build/'` (never `uhsdr/`: a job's fork worktree is no copy), so a job that is running or paused keeps its worktrees even when its fork worktree has no commits yet.

## Merges

The coordinator merges job branches with merge commits (CORE §3.4), into `pmr171` in the fork and `master` here, runs the merge checks once on the result, pushes the fork first, then `master`, and checks the authors after (`git log --format='%an %ae'`). A pre-push hook enforces the order: `tools/merge-push-guard.sh`, installed as `.git/hooks/pre-push` in both repositories (`exec /home/user/Work/pmr171-open-source/tools/merge-push-guard.sh main "$@"`, `fork` in `uhsdr/`), refuses a push of `master` or `pmr171` carrying a merge newer than the last finished merge check; it needs the check's `result pass` line, so a check that ran but failed refuses the push too. So merge only when the check is about to start: a merge sitting on `master` blocks every other push of `master` (the status file too) until the check passes (4 Dec 2026).

A brief's Checks for a job that changes fork code come from `tools/merge-check.sh`, narrowed to the part the change reaches; a job that changes or adds a call in `ui_driver.c`, `ui_menu.c` or a `pmr171_*_glue.c` file always runs panelsim, since a missing stub only shows there (check 36, 4 Dec 2026: parity-fix-2 called `Pmr171Flash_FreeSlots` from `ui_driver.c` with no stub, and its brief had no panelsim). The checks: besides the builds and tests, `tools/panelsim/check.py` (it links `ui_driver.c` and other fork files against `tools/panelsim/main/stubs.c`, so a new call needs a stub there) and the other `tools/*/check.py` it runs. A job that must not run beside a merge check waits on its lock, `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, never on a `pgrep -f` pattern, which also matches the waiting shell and any shell whose command holds the name (2 Dec 2026).

A job's main and fork bases pair: the fork commit the main commit was built and checked with (both `origin/master` and `origin/pmr171`, both one job's branch, or both the coordinator's local merge). A main base from one line and a fork base from another fails the build on glue that needs main code the main base lacks (8 Dec 2026: `js8-first` on js8-words with the local merge's fork).

`tools/merge-check.sh` always checks the main checkout (`~/Work/pmr171-open-source` and its `uhsdr/`), wherever it is started from: merge the branches into `master` and `pmr171` there, run it, and push when it passes. While it runs, the main checkout's branch, HEAD and files stay as they are: no checkout, commit or edit there until it ends, since the builds read the files and embed HEAD (10 Dec 2026: a checkout during a check swapped the files under it for a few seconds). A merge made in another worktree is not what it checks (8 Dec 2026: a run started from the `integ-8` worktree checked master for an hour).

## Tracing the stock image

`tools/stock-ana.sh CMDS` runs `~/Work/pmr171-re/tools/ana.py` on the SWD backup's app (the flash dump from offset `0x20000`), never on `vendor/.../FW-NEW.bin`, which differs from the radio. The app copy and its cache stay in `~/Work/pmr171-ana`, outside every repository. `STOCK_ANA_PART=boot` reads the bootloader (sector 0, linked at `0x08000000`) from `~/Work/pmr171-ana-boot`.

## Builds and tests

- `tools/build-uhsdr.sh [bootloader|firmware|both|firmware-pmr171|firmware-pmr171-negtest|firmware-pmr171-boot|firmware-pmr171-rx]`: summary only, logs in `build/`.
- A job that changes fork code builds `firmware-pmr171-rx` as well as `firmware-pmr171`: the merge check builds both, and code that calls TX-only functions breaks only the receive-only image (8 Dec 2026: integ-11's merge check failed on the beacon row after nine fix jobs had built only `firmware-pmr171`).
- Every test, simulator and runner goes through `tools/capped.sh` (4 GB, no swap, its own unit): a runaway is killed alone instead of the session. It runs in a systemd unit that passes only PATH, HOME and CLAUDE_JOB_DIR: give any other variable inside it, `tools/capped.sh env NAME=value CMD` (8 Dec 2026: `PMR171_SCOPE_OLD=1 tools/capped.sh ...` quietly built the default image).
- `make -C firmware check test` (5-15 min, longer when other jobs load the machine: the store test's power-loss cases take 2-3 min each; run it detached); `python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`; `tools/pinmap/check.py`.
- One heavy build at a time: the machine is shared. `tools/build-uhsdr.sh` waits for load, memory and our other builds, then builds at low priority; any other heavy job checks the same first.
- UHSDR's `bool` is `int` (`uhsdr_types.h`, skipped when `bool` is already defined). In a fork file, include our headers that bring `<stdbool.h>` (`gps.h`, `fx.h`, `oproto.h` and the like) after every UHSDR header, and keep `<stdbool.h>` out of the glue headers UHSDR files include: otherwise UHSDR's structs get a 1-byte `bool` in that file only and the image reads them at the wrong offsets. The merge check's warning count catches it as `-Wlto-type-mismatch` (30 Nov 2026, the `gps` merge: 7 of them).
- A shared UHSDR file that calls a PMR-171 symbol keeps the call inside `#ifdef PMR171_BOARD` with UHSDR's own code in the `#else`, or the symbol's source goes in the generic image's `SRC` too. An agent's syntax-only check can't see a link error: briefs that change shared fork files say this, and the merge check's `both` build is what catches it (check 23, 3 Dec 2026: the manual notch's width broke `fw-i40h7`'s link). A new fork symbol the panel shows needs a stub in `tools/panelsim/main/stubs.c` (check 24).

## Standing answers

- The fork's Makefile points at this repository's `firmware/` modules instead of copying them (the user, 27 Nov 2026: the UHSDR fork is its own repository, `uhsdr/`, branch `pmr171`).
- Image letters (the owner, 2 Dec 2026, on image U): there is no image W; the next flash after U is X.
- No Hamlib report goes upstream (the user, 29 Nov 2026, 23:06 UTC).
