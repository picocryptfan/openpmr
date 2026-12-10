# test10-notes: the public text for 1.0-beta1-test.10 (10 Dec 2026)

Branch `test10-notes`, brief `docs/briefs/test10-notes.md`. Docs only; nothing published, no tag, no release. Commits: CHANGELOG 31b72f6f, release notes db921014, README 562dee77, post e30d2587.

- Files: `CHANGELOG.md` (test.10 section, date "(date when published)"), `docs/public/release-notes-test10.md` (new), `README.md`, `docs/public/facebook-post.md` (163 words, three links as test.9's brief, earlier post kept below).
- Sources: the reports named in the brief, `STATUS.md`, `docs/reports/stock-377.md` via STATUS; `radio-check-1.md` read from branch `radio-check-1` (it isn't on master).
- Slip: the first commit (31b72f6f) carries two trailer lines from the harness's attribution reminder, against the project's rule; it was already pushed, so it is not rewritten. Later commits have none.
- Brief against the records: the brief says "the same with TUNE". The radio's TUNE key switches the tuner (held-off on long press); the tuning carrier is hold `.` (tester-guide). The notes say "the tuning carrier (hold `.`)". Change if you meant the other.
- Not recorded, so not claimed: whether PA9 fixes the current; the PA panel used from the radio's own keys; the sound of Handset volume; PSK31, APRS and NAVTEX by a client (no decode, cause not known); the calibration import after install (radio-check-1 row 1).
- Stale lines I removed from README after checking against CHANGELOG/reports: "Crypt and hopping isn't in the Settings app" (test.9 moved it), "the app's firmware list wants a GitHub token" (test.7 fixed it), and the "mode set from the link dropped for FM/AM" bug (cat-modes). Please confirm.
- Added to known bugs: trims read only (keep-audit 8).
- Download link in the post uses tag `v1.0-beta1-test.10`, which doesn't exist yet.
- Checks: every repository link in the release notes and README resolves (`ls`); no avoid-words hit; no calibration values, tester names or TX-outside-ham text.
- Left unchanged: `docs/tester-guide.md` (still says test.8 in places; not in the brief).
- Next: the coordinator's read; the date in the CHANGELOG heading when published.
