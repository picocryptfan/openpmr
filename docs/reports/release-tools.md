# release-tools report (3 Dec 2026)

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

## Still open
The daily routine (D1 to D4); the toolchain pin (gap E); the private path list for the owner to confirm; build-twice's time-dependent string.

## Next
1. A job to make `UHSDR_BUILD_DAT` reproducible, then run `tools/build-twice.sh` again (expect identical hashes).
2. Wire `PMR171_RELEASE_NAME` into the menu's version line and the HELLO reply.
3. The daily routine (D1 to D4).
