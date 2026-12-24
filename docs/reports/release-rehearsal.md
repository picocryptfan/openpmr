# Release rehearsal: the candidate steps, dry run (22 Dec 2026)

Brief: `release-rehearsal` (release audit items 10 and 11). Base `origin/master` 9dbee000. Branch `release-rehearsal`. No radio, nothing public: the tag and the push ran in a throwaway clone (`git clone --shared`) with a throwaway bare remote in the job folder, never in this repository's refs.

Name used: `0.0-rc1`. The brief's `1.0.0-rehearsal` is refused by `tools/release-version.sh`, which takes only `X.Y[-alphaN|-betaN|-rcN][-test.N]`: 1.0 is `1.0` to the tool, not `1.0.0` (question 3).

## Checklist boxes

| Box | Run? | Result |
|---|---|---|
| 1.1 jobs merged, docs listed | read only | the coordinator's; not checked here |
| 1.2 version commit | ran, `release-version.sh 0.0-rc1` | worked after two fixes (below); 128 pull requests listed since test.11, 0 branch-internal merges |
| 1.6 (was a second 1.3) TX Lock default | ran | now set by the tool: 0 for `0.0-rc1`, 1 for a `-test.N` name |
| 1.3 `release-tag-check.sh` | ran | refused, rightly: HEAD not pushed; no tag; a lightweight tag. Passed: annotated local tag, clean, pushed to the bare remote |
| 1.4 tag push | not run (PUBLIC) | read the commands `release-tag-check.sh` prints; they name `git tag -a` and the push |
| 1.5 `git describe --tags --exact-match` | ran | `v0.0-rc1` |
| 2.1-2.3 merge check | not run | the merge-check queue's job (no full suite in a job). Read `check-135`'s record: its format did not match 2.2's text (fixed in the checklist) |
| 2.4 page load | read | `page load: pass` is in `check-135`'s record |
| 3.1-3.6 `build-twice.sh` | not run | a merge check ran all through this job (5 processes at the job's start and at 06:01 UTC): handed back, command below. `tools/toolchain-check.sh` ran: `toolchain: ok (19 entries)` |
| 3.7 layout and eeprom checks | not run | part of the build |
| 4.1-4.5 radio rows | not run | the owner and the radio |
| 5.1 `source-archive.sh v0.0-rc1 $R/source` | ran | rc 0; 39,566,997 bytes, 3,906 entries. Refusal of an output folder inside a repository: rc 2, nothing left |
| 5.2 `sha256sum -c`, a look inside | ran | OK. No top-level `vendor/` or `swd/`, 0 private paths. The 8 names matching bin/elf/key/dump are our own code (`development/hw-dump/`, `uhsdr/.../freedv/dump.c`, an issue template), not dumps |
| 5.3 keep bundles in `~/Work/rc/` | not run | nothing real to keep |
| 5.4 `release-files.sh $R` | ran, stand-in image | rc 0, `sha256sum -c` OK. The image was the main checkout's 15 Dec `build/uhsdr/FW-NEW.bin`, not this commit's build |
| Gap C `daily-release.sh --dry-run` | ran | refused every real merge record before the fix (below) |

## Tool fixes (each test failed before its fix, passes after)

- 35ff0b18 `release-version.sh`: the changelog list is `--first-parent` (it listed every "Merge master into ..." inside branches), and a top `## Not released yet` section becomes the new entry (it was left below the new entry). `test-release-version.sh` ran on the live `CHANGELOG.md` and header, so 4 of 18 failed on master; it now builds a fixture. Before: 3 of the new checks failed on the old tool; after: 24/0.
- 4dfee4ee `release-version.sh` sets `PMR171_TX_LOCK_DEFAULT` from the name (1 for `-test.N`, else 0), as the checklist and the header's comment say; master's header holds 1, so a 1.0 made by hand could ship with TX Lock on. Test: 26 passed, 0 failed.
- 0c27ece5 `daily-release.sh` read the merge record's first line, which `merge-check.sh` now writes as "builds outside the check wait for it: yes", so it named "main the" and refused every record. It now reads the `checked commit <hash> tree <hash>` line and compares the full hash. The test's fixture follows the current record: old tool 8 passed, 6 failed; fixed tool 14/0.
- 9d8d0efe (docs) checklist 1.2 and 1.6 say what the tool does; 2.2 reads the record as written now.

## Tests

On 4dfee4ee: `test-release-version.sh` 26/0. On 0c27ece5: `test-daily-release.sh` 14/0. On 9dbee000 (tools unchanged since): `test-release-check.sh` 14/0, `test-release-files.sh` 10/0, `test-toolchain-check.sh` 6/0. Each test needs `CLAUDE_JOB_DIR` set; run without it, all five stop at once.

## Found, not changed

- Tag `v1.0-beta1-test.12` is on origin: lightweight, at 140d0ccf (21 Dec 2026), not reachable from master, while the header and `CHANGELOG.md` stop at test.11. `release-tag-check.sh` would refuse it. Who made it and why is not known.
- Size: the 15 Dec image is 1,176,864 bytes; the checklist gives `make-update.py`'s limit as 1,179,648 (2,784 bytes left). Master's image size today is not known until 3.x runs.
- Docs out of date: checklist 1.4 and 1.5 still speak of two repositories and two hashes (one since issue #2).

## Questions for the owner (yes or no)

1. Gap D: keep the PRIVATE list in `tools/source-archive.sh` as it is (CLAUDE.md, STATUS.md, the handoff, `.claude/`, `docs/briefs/`, `docs/reports/`, the status archive)? Recommended yes: the repository is public, so the list trims the archive and hides nothing. Silence: it stays as is.
2. Gap E: ship 1.0 with the toolchain pinned to this machine's Arch packages, said in the notes, and a portable pin as a job after 1.0? Recommended yes. Silence: as is.
3. The 1.0 release name is `1.0` (the tool's form, not `1.0.0`)? Recommended yes. Silence: `1.0`.

## Next

- 3.1-3.6, when no merge check runs and `df -h ~` shows 1.5 GB or more: from a clean checkout of master, `R=~/Work/rc/rehearsal; tools/build-twice.sh "$R"`, then compare the two SHA-256 and the size in `$R/build-twice.txt`; delete `$R` after.
- Then 2.x (the queue), 4.x (the owner), and the real `daily-release.sh` run (gap C, the owner's OK).
