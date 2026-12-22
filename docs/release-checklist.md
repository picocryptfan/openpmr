# Release checklist: Beta 1 and the builds after it

`RELEASE.md` (§2 to §8) made concrete for this project. Written 3 Dec 2026 for Beta 1 (phase E and after, `docs/release-1-roadmap.md`). Run it in order: a step that fails stops the release until its fix is in and the run starts again from step 1 of its section. Each step is a checkbox, with the exact command or who does it. Nothing goes public without the owner's word (`CLAUDE.md`, `LAUNCH.md`): the steps that would are marked PUBLIC. `$R` is the release's work folder outside every repository, for example `~/Work/rc/<name>`; build outputs, stick images and archives never go in git.

## 1. The candidate (coordinator, with the owner's word for the tags)

- [ ] 1.1 Every job for this release is merged in both repositories, and the status file lists the docs each one made out of date.
- [ ] 1.2 The version and changelog commit: one commit that sets the version and adds its changelog entry; docs go in commits of their own. A build for testers gets its label in the version name here, before the build (as in `1.0-beta1-test.2`, `RELEASE.md` §7), so the radio shows which build it runs. 6.6 looks for the old version number in every doc. Tool: `tools/release-version.sh NAME [SINCE_REF]` writes the name into `PMR171_RELEASE_NAME` (the fork's `drivers/pmr171/pmr171_release.h`), sets `PMR171_TX_LOCK_DEFAULT` from it (1.6), and makes the `CHANGELOG.md` entry: the "Not released yet" section becomes the entry, with the pull requests merged since the last tag listed above its text to edit by hand. It edits files only, so the commit is the coordinator's.
- [ ] 1.3 Record the commit: `git -C ~/Work/pmr171-open-source rev-parse HEAD` (`uhsdr/` is part of it since issue #2). The worktree is clean (`git status --porcelain` prints nothing) and pushed. Tool: `tools/release-tag-check.sh TAG` checks 1.3 to 1.5 (clean, pushed, annotated tag, HEAD is the tagged commit); it never tags, and prints the `git tag -a` commands to run once the owner says so.
- [ ] 1.4 Tags: the owner's word is needed. Ask in the thread with the two commit hashes, then tag the same name in both (`git tag -a rc1 <hash>` in each repository, `git push origin rc1`). Tags stay in the private repositories until the owner says public.
- [ ] 1.5 The build below runs from the tagged commits only: `git describe --tags --exact-match` in both, and the same hashes as 1.3.
- [ ] 1.6 TX Lock's default: `PMR171_TX_LOCK_DEFAULT` in `pmr171_release.h` is 1 in a tester build (the owner, 4 Dec 2026: 1.0-beta1-test.1 ships with TX Lock on) and 0 in every other build. `tools/release-version.sh` sets it in the 1.2 commit from the name (1 for a `-test.N` name) and prints which; say which in the changelog entry.

## 2. The merge check on those commits (coordinator)

- [ ] 2.1 No other build is running, then `setsid -w nohup tools/merge-check.sh >/dev/null 2>&1 & echo $!` and wait on that pid (`timeout 270 tail --pid=PID -f /dev/null`, repeated).
- [ ] 2.2 `build/merge-check.txt`: its last lines are `result pass`, the `record` line and `DONE`, and its `checked commit <hash> tree <hash>` line names the commit of 1.3. A `result FAIL` line, or hashes that differ, fails the step. The pre-push guard reads the same file.
- [ ] 2.3 The check's tests are the full suite for Beta 1: panelsim, rfswitch, boardio, boardchips, pinmap, swd, firmware, hamlib, pmr171, web, the page load and the mockup render. Copy the counts into the release notes' record.
- [ ] 2.4 The page load, for every build, test builds included: `build/merge-check.txt` has `web page load rc=0: page load: pass, 2 cases`; by hand, `tools/capped.sh timeout 120 node tools/page-load.js`. It opens `web/index.html` in headless Chromium as is and with Web Serial absent, clicks Try the demo and Ask for control, and fails on any script or console error or when the demo's frequency doesn't show. The desktop app loads the same page, so a failure stops the build (test.10 shipped with a script error at load that the node tests can't see).

## 3. The stick image, twice (coordinator)

- [ ] 3.0 Submodules checked out at the commits the tree records: `git submodule status` shows no line starting with `-`, `+` or `U` (`git -c protocol.file.allow=always submodule update --init`, as `docs/working.md` says); `tools/build-twice.sh` refuses otherwise.
- [ ] 3.1 `tools/build-uhsdr.sh firmware-pmr171` (waits for the build lock; it cleans first). Rc 0, 0 errors, and the layout, eeprom, pin and SAI checks ok. Its warnings are at or below `tools/warnings-baseline`. The toolchain is pinned in `tools/toolchain.txt` (package versions and SHA-256 of the compiler, assembler, linker and library files); `tools/toolchain-check.sh` compares this machine with it and a difference fails the step. Tool: `tools/build-twice.sh $R` does 3.1 to 3.6 and writes `$R/build-twice.txt` with the toolchain check's result line, the toolchain line and both hashes; on a mismatch it lists the symbols and sections that differ.
- [ ] 3.2 `python3 -I tools/make-update.py`, which writes `build/uhsdr/FW-NEW.bin` and refuses an image the bootloader would not start. Then `mkdir -p $R && cp build/uhsdr/FW-NEW.bin $R/FW-NEW.1.bin && sha256sum $R/FW-NEW.1.bin`.
- [ ] 3.3 The same two commands again from nothing (`tools/build-uhsdr.sh firmware-pmr171`, `python3 -I tools/make-update.py`), copied to `$R/FW-NEW.2.bin`.
- [ ] 3.3a Nothing is committed in either repository from 3.1 to 3.4, docs included: the image carries the main repository's commit (the ABOUT app), so a commit between the two builds makes them differ (7 Dec 2026: a test-plan commit did, and the double build was redone).
- [ ] 3.4 `sha256sum $R/FW-NEW.1.bin $R/FW-NEW.2.bin`: the two SHA-256 are the same, or the step fails. A mismatch means the build is not reproducible (a date, time or path in the image): find it, fix it in a job of its own, and restart from section 1. Nobody publishes an image whose second build differs. (Not yet tried: gap B.)
- [ ] 3.5 Size: `stat -c %s $R/FW-NEW.1.bin` is under 1,703,936 bytes, the point past which the bootloader's erase reaches sectors 14 and 15, which hold the unit's own store (`docs/install.md`). `make-update.py` is stricter and refuses an image past sector 9 (1,179,648 bytes from `0x08020000`), which keeps our config store in sectors 10 and 11 safe too. The bootloader writes from `0x08020000` (sector 1) whatever the size, so sector 0 is never in range. Record the size and the "erases sectors 1-N" line `make-update.py` prints.
- [ ] 3.6 The file is named exactly `FW-NEW.bin` when it goes on a stick or into a release. Once 3.4 and 3.5 pass, `cp $R/FW-NEW.1.bin $R/FW-NEW.bin`: the one copy the tests and the release use. Its SHA-256 (the same as 3.4's) goes in every record below.
- [ ] 3.7 The package check, as the nearest of `RELEASE.md` §3 for a firmware image: no keys, calibration or model files in the image (the archives are checked in 5.1 and 5.2); `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and `tools/check-pmr171-eeprom.sh` on its ELF pass. There is no signing step: the stock bootloader checks no signature, so the SHA-256 is what a user compares.

## 4. The must-pass rows, on that exact file (owner there)

- [ ] 4.1 The owner's OK in the thread to flash this file, and agreed device hours (`CLAUDE.md`). A tested restore from the stock backup (`~/Work/pmr171-re/swd/dump-*/flash_2M.bin`, local only) is in hand first.
- [ ] 4.2 Every row of `docs/test-record.md` groups A (install and the way back) and B (TX protections) runs on `$R/FW-NEW.bin`, by the rules in its top section: SWD rows through `python3 -I tools/swd/run.py <row> ...`, each key-up with the owner there and their OK for it. Each result line has the date (UTC), the commit, the size and SHA-256 of the file, pass or fail, and the SWD record's name. Before each flash, `sha256sum` of the `FW-NEW.bin` on the stick equals 3.6's; any other hash stops the row. Group A's SWD reads of sectors 0, 14 and 15 and the serial EEPROM match the stock backup after each install and each way back.
- [ ] 4.3 Groups A and B all pass. A fail is never edited out: it stays, the fix gets a new row, and a fix means a new candidate from section 1.
- [ ] 4.4 Open, skipped, partial and failed rows of group C and every row from earlier runs move to the notes as "not yet tried". The test record moves to this build.
- [ ] 4.5 The user's own way of using it: one pass with the radio set up as the owner uses it (modes left on, nothing connected). Each bug found becomes a row.

## 5. The source archives (coordinator; GPLv3 needs them beside any binary given out)

- [ ] 5.1 `tools/source-archive.sh <tag> $R/source` makes `pmr171-open-source-<hash>.tar.gz` (`uhsdr/` inside) and `SHA256SUMS`. It needs an output folder that is new or empty and outside every repository, leaves the internal paths out of the main archive (its PRIVATE list: `CLAUDE.md`, `STATUS.md`, the handoff, `.claude/`, `docs/briefs/`, `docs/reports/`, the status archive; the owner's to confirm, gap D), fails if the archive lacks `uhsdr/` or holds a top-level `vendor/` or `swd/` path, a private path, a flash dump, a key or a build output, and removes what it wrote on any failure.
- [ ] 5.2 `cd $R/source && sha256sum -c SHA256SUMS` passes. Nothing under `vendor/` or `swd/`, no key, dump or build output, and no file holding this unit's calibration or the owner's personal details is in either (`tar -tzf` each and look; `tools/swd/` is our own tooling and is expected).
- [ ] 5.3 Every released bundle is kept in `~/Work/rc/` with its notes, so a later release can reuse an upstream archive that has gone.
- [ ] 5.4 The release folder, one checksum file for all: `mkdir $R/out && cp $R/FW-NEW.bin $R/source/*.tar.gz $R/out/ && cd $R/out && sha256sum FW-NEW.bin *.tar.gz > SHA256SUMS && sha256sum -c SHA256SUMS`. Its `FW-NEW.bin` line equals 3.6's hash. This is the `SHA256SUMS` of 6.1, 7.1 and 7.3 (by hand until gap C's script). Tool: `tools/release-files.sh $R` does this, with the size and extra-file refusals.

## 6. The release notes (coordinator, under `STYLE.md`)

- [ ] 6.1 Notes file in `$R/notes.md`. It says what changed; where it runs (the PMR-171 only, and the model tables for the TBR-119 and Q900 not yet shipped); how to download and check it (the `SHA256SUMS` line for `FW-NEW.bin` and for each archive).
- [ ] 6.2 Each feature marked "tried on the radio" (with the test-record row) or "not yet tried". Nothing is called present that no row has run.
- [ ] 6.3 Known issues: every open item from `docs/test-record.md`, `docs/device-runs.md` § Known limits and the open bug rows.
- [ ] 6.4 The way back to stock: the exact steps from `docs/install.md` (the stock release's own `FW-NEW.bin` on a stick, and the SWD backup route), tried at least once on the radio this release (row in group A).
- [ ] 6.5 For a test build, a "What to test" part. Before a final: search the notes for placeholders, TODO and any part meant only for test builds, and take them out.
- [ ] 6.6 The user guide and `docs/install.md` ("draft" gone only once a row tried it), the README and every doc: search them for the previous version number and for each thing the release changed. The app's setup guide and its "what's new" cover each new feature.

## 7. Publish (PUBLIC steps: the owner's word first, in the thread)

- [ ] 7.1 Test builds go to testers (phase F) only with the owner's word in the thread, to the testers the owner picks, as a private pre-release with `$R/out` (`FW-NEW.bin`, the archives, `SHA256SUMS`) and the notes. Its version name carries the label set in 1.2. Never into git.
- [ ] 7.2 PUBLIC: the owner says go (`LAUNCH.md`): name, repositories or a source mirror, README, bug form. A new public repository gets a description, topics, the licence, `SECURITY.md`, a privacy note and a social preview image first (`RELEASE.md` §6). `master` holds private paths (5.1's PRIVATE list), so it can't be pushed as it is: how the public side is kept (a public branch that never held those paths, kept by fast-forwards, or a source mirror) is the owner's choice before the first push (gap D). Push the fork's side first, then the main one; before each push, the public tree equals the release commit minus the private paths, file for file. A commit mixing private and public paths needs the owner's word. Tool: `tools/public-tree-check.sh <main tag> <public checkout>` lists every file added, missing or changed against `git archive` minus the PRIVATE list.
- [ ] 7.3 PUBLIC: the release on the public repository, with exactly the files users need (`FW-NEW.bin`, the source archive, `SHA256SUMS`, the notes), marked latest; a private tag on the release commit.
- [ ] 7.4 As a stranger: download each file, `sha256sum -c`, the sizes match, the tag points at the right commit, the latest release is the new one. The firmware has no updater, so `RELEASE.md` §7.3's update offer does not apply.

## 8. Around the release

- [ ] 8.0 The public summary (every version on GitHub, test builds too): `README.md`'s works, doesn't, not tested and known bugs, and `docs/public/facebook-post.md`, from `CHANGELOG.md` and the test results. Each version's post is short: what the update fixes and brings, and it always ends with three links: the SimpleX group, the GitHub repository and the Facebook group, https://www.facebook.com/share/g/1AQC6XLp1Q/ (the owner, 8 Dec 2026: "Always include the simplex and github links at the bottom" and "include this group link"). The GitHub release gets the same description at more length.
- [ ] 8.1 Backups: push every branch in both repositories, then bundle them (`GUIDE.md` §4), and export any test record kept outside git.
- [ ] 8.2 The status file: "Pick up here", a Usage line, and what shipped. The hand-off for the public site and listings, one per release (even when nothing changes), and the launch kit refreshed from the notes.
- [ ] 8.3 Send the owner what's new and what to test.
- [ ] 8.4 At 1.0 and each x.y.0 after it (not at a beta): the whole-code clean on the code changed since the last one, or the full pass if it has come due (`GUIDE.md` §4).

## After the first public release, which needs the owner's word (standing OK: "push daily updates on the github after release until the project is stabilized", 3 Dec 2026)

Each day with changes, in this order; no update on a day without changes:

- [ ] D1 Merge check on the day's commit (2.1 and 2.2). `tools/daily-release.sh NAME OUTROOT` refuses unless `build/merge-check.txt` passed for HEAD, clean and pushed; the merge check itself is still started by the coordinator.
- [ ] D2 Build twice and compare SHA-256, size check (3.1 to 3.6); source archives and the release folder (5.1, 5.2, 5.4). `tools/daily-release.sh` runs `tools/toolchain-check.sh`, `tools/build-twice.sh`, `tools/source-archive.sh` and `tools/release-files.sh` into `OUTROOT/NAME/` and writes `notes.md` (merge subjects since the last daily, each "tried on the radio | not tried" for the coordinator to fill).
- [ ] D3 The no-key-up device rows of groups A and B on that exact file, by hash (4.2), on our radio. Each flash needs the owner's OK in the thread (`CLAUDE.md`), unless the owner gives a standing one for these rows. A change on the TX path waits for its TX test with the owner there, and that update goes out only after it.
- [ ] D4 Push the source, then publish the beta build with `FW-NEW.bin`, the source archive, `SHA256SUMS` and short notes (what changed, tried or not tried). Every build ships with its source and SHA-256. No tag unless the owner has said the standing OK covers one.
- [ ] D5 Testers' bug reports become test rows. Stable, as the roadmap proposes and the owner has not yet confirmed: 2 weeks with no bug that bricks, loses settings or keys TX wrongly, and the owner says when. Then the standing OK ends: releases go back to this list, one per finished feature, each with the owner's word.
- `tools/daily-release.sh` does D1, D2 and the notes, stops itself on any failed step and says why, and prints D3 and D4 as not done: each needs the owner's OK. D3 and D4 stay by hand.

## Gaps: steps whose tool does not exist yet

- A. Done: `tools/release-version.sh` (1.2), and the name on the radio and over the protocol (`docs/reports/release-name.md`): the start-up screen, the menu's Firmware row and HELLO_ACK show `PMR171_RELEASE_NAME`. What is left: the images built under the lock, and a look at the start-up screen and the Firmware row on the radio (the row's width is not checked).
- B. Done: `tools/build-twice.sh` (3.1 to 3.6). Reproducible since `tools/build-uhsdr.sh` sets `SOURCE_DATE_EPOCH` to the fork's last commit: on main c0a64ef and fork 67b5be95 (3 Dec 2026, after merge check 29) the two builds gave the same SHA-256, abac7050…, 1,134,912 bytes.
- C. `tools/release-files.sh` (5.4) is done. `tools/daily-release.sh` (D1, D2, notes) is done and tested with `--dry-run` only (`tools/test-daily-release.sh`); not yet run for real. Left: D3 and D4, which need the owner's OK, and the merge check being started by the routine (it holds the build lock).
- D. Done: `tools/release-tag-check.sh` (1.3 to 1.5) and `tools/public-tree-check.sh` (7.2). Left: the private path list is still a default in `tools/source-archive.sh` for the owner to confirm, and how the public side is kept.
- E. Done: `tools/toolchain.txt` and `tools/toolchain-check.sh` (`tools/test-toolchain-check.sh`), run first by `tools/build-twice.sh`. Left: the pin is of this machine's Arch packages (gcc 16.2.0-1, binutils 2.47-1, newlib 4.6.0.20260123-1); another machine passes only with the same packages, and a package update means a new pin (`--write`) chosen on purpose.
