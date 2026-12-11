# rel11-prep: test.11's public text, drafted (10 Dec 2026), not published

Brief `docs/briefs/rel11-prep.md`, branch `rel11-prep`. No tag, release or master push. Sources: reports of the 26 merges after test.10's tag f3058a20 (origin/master 4afb0d8a), and radio-check-6 from `origin/radio-check-6`. Text only, no tests run.
- `CHANGELOG.md`: test.11 section (date a placeholder) above test.10's, 23 lines, each item tried (with its radio-check row) or not tried; the import fix and re-import step, the new store layout and older-build empty list, and the HF key-up changes (not keyed) are in.
- `README.md`: works, doesn't work, built-not-checked and known-bugs lines updated. `docs/public/facebook-post.md`: test.11 post above test.10's, marked draft.
- At publish: README Status paragraph and release-notes link still say test.10 (no release-notes-test11.md); the date and download link (tag name assumed from test.10's pattern) are placeholders; `docs/release-checklist.md` untouched.
Unsourced or single-source claims:
- Merge 19 (radio-check-6, storecheck-l3) isn't in origin/master: the store-check layout 3 line is from the commit subject 3a7a94ca only.
- "CW refused while the exciter's path isn't known" is from txc-cw-tone's text, "V/UHF still refused" from vu-exp2 and queue-audit: neither checked in the code.
- The "update both radios" hop advice is from keyslot-fix's report. The post's "the same 34 channels the stock has" rests on matching counts (34 in use, 33 named), not a field-by-field compare.
- Whether any key-up change fixes HF power: not known (said so). Keyslot fix, FM close cap, kept frequencies after a restart and the web Run dialog: not tried (said so).
- I read each report's main lines, not every line; the research-only reports get one summary line.
