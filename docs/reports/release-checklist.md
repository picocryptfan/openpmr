# Report: release-checklist

Branch `release-checklist`, from master a733699. Written 3 Dec 2026.

- `docs/release-checklist.md` (be7d720): 41 checkboxes in 8 sections plus the daily steps. 1 candidate and tags (5), 2 merge check (3), 3 stick image built twice, SHA-256 compared, size (7), 4 must-pass rows on that file (5), 5 source archives (3), 6 release notes (6), 7 publish (4, the public ones marked), 8 around the release (3), after release D1 to D5 (5), then a gaps list.
- `tools/source-archive.sh REF_MAIN REF_FORK OUTDIR` (14571f5). Test on master (35fa54569d) and the fork's `pmr171` (00baa570d4) into `$CLAUDE_JOB_DIR/tmp/rc-out`: archives 2,347,677 and 36,367,081 bytes (1,156 and 2,809 paths), `sha256sum -c` passed, no top-level `vendor/` or `swd/` path in either. Output deleted. It refused OUTDIR inside the worktree (`docs/x`) and inside the fork (`uhsdr/x/y`) without creating the folder, and refused an unknown ref.
- The first draft of the script's check matched any `swd/` path and failed on `tools/swd/`, our own committed tooling (4 paths). The check now matches only top-level `vendor/` and `swd/`; the archive holds only `tools/swd/` of that name.
- The size limit: the checklist uses 1,703,936 (brief, `docs/install.md`) and also notes that `tools/make-update.py` refuses past 1,179,648 bytes (sector 9), which is stricter.
- Steps without a tool (gaps in the checklist): version and changelog script; a build-twice comparison (reproducibility never shown, the step may fail on first run); a script collecting the release files with their `SHA256SUMS`; the daily routine; tagging both repositories and the public-tree check.
- Left out of `RELEASE.md`: signing and the signing fingerprint (§3.1, §3.3: the stock bootloader checks no signature, so the SHA-256 is the check); the app-ID and update-offer checks (§7.3, no app); the public repo's description, topics, `SECURITY.md`, social preview (§6, belongs to `LAUNCH.md`); the whole-code clean (§8, a minor-release step). Phase F and G are in step 7 only as pointers.
- Also changed: the phase E row of `docs/release-1-roadmap.md` points to the checklist. No builds, no device, no tags run.

Next: Opus review.
