# release-tools and release-tools-2 report (3 Dec 2026)

Branch `release-tools` in main and the fork. Scripts and their tests (all pass; tests run in clones or dummy folders under the job folder, never a real tag):
- `tools/release-version.sh NAME [SINCE_REF]` (gap A): name pattern `1.0`, `1.0-beta1`, `1.0-beta1-test.2` (also alpha, rc); refuses others, a repeat name and an unknown SINCE_REF; edits files only. `tools/test-release-version.sh`: 17 pass (6 bad names, repeat, bad ref, entry text, default since = last tag).
- `tools/release-files.sh R` (gap C, 5.4): `tools/test-release-files.sh`: 9 pass (1 pass, 6 refusals: out exists, FW missing, archive missing, extra file, 1,703,936 bytes, R in a repository; plus 1,703,935 accepted and no out/ left behind).
- `tools/release-tag-check.sh TAG` and `tools/public-tree-check.sh REF DIR` (gap D): `tools/test-release-check.sh`: 14 pass (missing tag with commands printed, lightweight tag, good tags, dirty, moved HEAD, dash name; archive passes, .git ignored, one added, one changed, one missing, one private file listed).
- `tools/build-twice.sh R` (gap B): run once, detached, on main 347f0ef and fork c4de59e (this worktree), about 8 minutes.

## Version place
New `PMR171_RELEASE_NAME` in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h` (inside `PMR171_BOARD`, default "dev"), written by the script. Nothing reads it yet: the menu shows `UHSDR_VERSION` (2.12.2, `src/uhsdr_version.h`) and no HELLO code carries a version string.

## Is the build reproducible? No.
- Toolchain: arm-none-eabi-gcc (Arch Repository) 16.2.0.
- FW-NEW.1.bin: 5347e840ee1da908ccd868a5bcb7585237f43cd7e2b9105d2e87ab08e6b75774
- FW-NEW.2.bin: edc6aac1908feaf9a77ce9e43435155c612fdc0c78bf43f8635ad617257e13c8
- Both 1,102,816 bytes (under 1,703,936). 3 bytes differ, all in the string at image offset 751284 ("fwt-" then `__DATE__ - __TIME__`, `UHSDR_BUILD_DAT` in `src/uhsdr_version.h`): the minute and second digits of `__TIME__`. Nothing else differs, so no path leaks. The fix (a fixed build stamp from the release name, or dropping the time) is its own job.
- The record: `/home/user/.claude/jobs/8d7d82b5/tmp/rt-r/build-twice.txt`.

## Checklist
Steps 1.2, 1.3, 3.1, 5.4, 7.2 and gaps A to D in `docs/release-checklist.md` name the tools.

## release-tools-2 (branch `release-tools-2`, main only, from 0f209a4)
- `tools/toolchain.txt` (gap E, commit ea005ad): pkg arm-none-eabi-gcc 16.2.0-1, binutils 2.47-1, newlib 4.6.0.20260123-1, and SHA-256 of cc1, cc1plus, lto1, lto-wrapper, collect2, as, ld, gcc, g++ and libgcc, libc_nano, libg_nano, libm, libnosys, libstdc++_nano, libsupc++_nano (the H7 flags and nano/nosys specs of the Makefile). `tools/toolchain-check.sh [FILE]` names each difference (also an entry missing from the pin or the machine), exit 1; `--write FILE` makes a pin. `tools/build-twice.sh` runs it first, records its last line in `build-twice.txt`, and stops before any build on a difference. `tools/test-toolchain-check.sh`: 6 pass (1 pass, one hash changed, one version changed, entry missing from the pin, no pin file, --write over the real pin refused).
- `tools/daily-release.sh [--dry-run] NAME OUTROOT` (gap C, D1/D2/notes): checks, then toolchain-check, build-twice, source-archive, release-files into OUTROOT/NAME/, notes.md (name, UTC day, both hashes, merge subjects since the newest earlier notes.md, "tried on the radio | not tried"); D3 and D4 printed as not done. One check beyond the brief: both repositories must be clean (the build reads the working tree, the merge check names commits). `tools/test-daily-release.sh` (dry-run, in clones): 15 pass (dry run, nothing written, notes since the last daily, none since; refusals: bad name, name exists, OUTROOT in a repository, merge check FAIL, no DONE, wrong main hash, wrong fork hash, no merge-check.txt, dirty fork, unpushed HEAD, unknown commit in the previous notes). No real run, no build.
- Checklist: 3.1, D1, D2, D-list note, gaps C and E updated.

## Still open
D3 and D4 by hand (owner's OK); the routine does not start the merge check; the private path list for the owner to confirm; build-twice now passes (3 Dec 2026, main c0a64ef, fork 67b5be95: two identical builds, `SOURCE_DATE_EPOCH` from the fork's last commit); the pin is of one machine's packages.

## Next
1. A job to make `UHSDR_BUILD_DAT` reproducible; wire `PMR171_RELEASE_NAME` into the menu and HELLO.
2. The first real run of `tools/daily-release.sh NAME OUTROOT` after a merge check passes (coordinator holds the build lock; about 16 minutes of builds).
