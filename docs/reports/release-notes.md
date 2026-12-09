# release-notes: report (9 Dec 2026)

Branch `release-notes`, brief `docs/briefs/release-notes.md`. Nothing published: no tag, release or push to master.

- Files: `CHANGELOG.md` (test.9 section on top, date left as "(date when published)"), `docs/public/release-notes-test9.md` (new, everything since test.6), `README.md` (status, built-not-checked, known bugs, testing), `docs/public/facebook-post.md` (new post of 169 words on top, the test.8 post kept below, the three links last).
- Placeholders: `[TX: filled in after the key-up test]` in the changelog, the release text, the README status and known bugs, and the post. TX-related lines carry the README's `<!-- TX -->` marker so they can be found and settled after the key-up.
- Source of the test.9 list: merges on master since the test.8 changelog commit 560f1bde, read from their reports (power-steps, power-limit, tx-indicator, tx-path, tx-carrier, acall/acall-2, fmapp, music, compass, about-scroll, scope-fix, redraw, apps-fix, settings-g7-10, menu-out, legacy-temp, battery-colour, js8-hb, hw-dump).
- Not recorded, so not claimed: whether any test.9 item was seen on the radio (all are written "built and tested on a computer, not yet checked on the radio"; if the owner saw some, those lines change); whether the radio has the compass or GPS module; any measured watts per power step.
- Conflict in the records: test.7's changelog says "TX works in this build", but `ptt-trace` and `tx-norf` say no path in test.8 could make RF, and the 9 Dec self-tests saw no forward power. I left test.7 and test.8 as written and kept the test.9 text to "built", never "works". The owner may want those two changelog lines corrected.
- The watt limit defaults (21 W HF, 6 W VHF/UHF) are from `txprotect.h`; the owner set HF to 25 W on the radio in a test (STATUS), a setting, not the default.
- README's "outside the ham bands TX power is about 5 mW, a fix is being built" is carried over from the test.8 text; I did not find whether it was fixed.
- Link check: every repository path in the new text exists (`ls`); the three URLs are as in the brief. No unit calibration values, no personal details.
- No code, build, device or test run: docs only.
