# release-tools-2: the toolchain pin (gap E) and the daily routine's script (gap C, D1 to D4)

Agent: pmr171-dev, Sonnet (scripts and their tests). Call budget 28, hard: about 4 for reading, 9 for item 1, 10 for item 2, the last 5 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 06:22 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/release-tools-2`, branch `release-tools-2` (main only, from master 0f209a4). Read `docs/release-checklist.md` by section (search "3.1", "D1" to "D5", "## Gaps") and `docs/reports/release-tools.md` (short). Search, don't read whole files: the headers of `tools/build-twice.sh`, `tools/source-archive.sh`, `tools/release-files.sh`, `tools/release-version.sh` and `tools/merge-check.sh` (what `build/merge-check.txt` holds: its first line names both commits, "result pass"), `~/claude-guides/claude-working-guide/RELEASE.md` §4 (the toolchain).

## What to do

1. **The toolchain pin** (gap E): `tools/toolchain.txt`, the exact versions of the three packages the build uses (`pacman -Q arm-none-eabi-gcc arm-none-eabi-binutils arm-none-eabi-newlib`) and the SHA-256 of the files that shape the image (the `gcc`, `cc1`, `as`, `ld` and `lto1` the build runs, and the newlib and libgcc archives it links: find them with `arm-none-eabi-gcc -print-prog-name=` and `-print-file-name=`); `tools/toolchain-check.sh` compares this machine with the file and names each difference, exit 1 on any; `tools/build-twice.sh` runs it first and records its result line in `build-twice.txt`. Test: a pass here, and a fail with a copy of `toolchain.txt` changed by one hash (point the check at it with an argument or variable, never by editing the real file).
2. **The daily routine's script** (gap C): `tools/daily-release.sh NAME OUTROOT`, D1 and D2 and the notes, stopping before D3 and D4: refuses unless `build/merge-check.txt` says "result pass" for the two commits HEAD is on now in both repositories and both are pushed; runs `tools/toolchain-check.sh`, `tools/build-twice.sh`, `tools/source-archive.sh` and `tools/release-files.sh` into `OUTROOT/NAME/` (outside every repository; refuses if it exists); writes `OUTROOT/NAME/notes.md`: the name, `date -u`'s day, the merge subjects in both repositories since the last daily (the newest `OUTROOT/*/notes.md` names its commits) and, for each, "tried on the radio" or "not tried" left for the coordinator to fill; then prints the D3 and D4 steps as not done (each needs the owner's OK as the checklist says). It stops on any failed step and says which. Test with `--dry-run` (each step printed, nothing built) and each refusal once, in throwaway clones under `$CLAUDE_JOB_DIR/tmp/r2-*` (`git clone -q --local`); never a real run (it builds, and the coordinator's merge check holds the build lock).

Update `docs/release-checklist.md`: steps 3.1 and D1 to D4 name the new tools; gaps C and E say what's left.

## Leave alone

Every file but the new scripts and `tools/toolchain.txt`, the one line in `tools/build-twice.sh`, the checklist, and this job's report. No builds, no `tools/build-uhsdr.sh`, `tools/build-twice.sh` or `tools/merge-check.sh` run, no tags, nothing public, no device, no USB serial port, no package installs. Delete the scratch output after each test. Don't touch `STATUS.md` or `docs/status-archive.md`. Other jobs, hop-glue and noise-tools-2, work in `firmware/`, `web/` and the fork.

## Report

Rewrite `docs/reports/release-tools.md` in place, at most 25 lines: keep its first job's lines; each new script and its tests (pass and refusal counts), the pinned versions, gaps still open, commits, Next (the first real run of `daily-release.sh` after a merge check passes). Commit and push after each item (`git push -q -u origin release-tools-2` the first time). Hand back at most 4 lines.
