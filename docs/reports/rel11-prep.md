# rel11-prep: test.11's public text, drafted (10 Dec 2026), not published

Brief `docs/briefs/rel11-prep.md`. Branch `rel11-prep`. No tag, release or push to master. Sources: the reports of the 22 merges after test.10's tag f3058a20 (read from origin/master 4afb0d8a) and radio-check-6 from `origin/radio-check-6`.

- `CHANGELOG.md`: a `1.0-beta1-test.11 - (date when published)` section above test.10's, 23 lines, each item marked tried (with its radio-check row) or not tried. Includes the stock import fix and the Import channels again step, the new store layout and the older-build empty list, and the HF key-up changes marked not keyed.
- `README.md`: a "seen on builds after test.10" line under What works; the CW, sub-tone and V/UHF line and the R/X and SPLIT line changed in What doesn't work; two "New in test.11" lines under Built, not yet checked; the 1000-channel extras bug replaced by four known-bug lines.
- `docs/public/facebook-post.md`: a test.11 post marked draft, not published, above test.10's, with the usual links.

## To do at publish (not done: nothing is published)
- README Status paragraph and the release-notes link still say test.10; release-notes-test11.md does not exist. The date and the download link (tag name `v1.0-beta1-test.11` assumed from test.10's pattern) are placeholders.
- `docs/release-checklist.md` untouched, as briefed.

## Claims I couldn't source or that rest on one report
- Merge 19 (radio-check-6, storecheck-l3) is not in origin/master yet: the store-check layout 3 line is from the commit subject 3a7a94ca only, and radio-check-6's rows come from its branch's report.
- "CW refused while the exciter's path isn't known" is from txc-cw-tone's text (`TXC_NK_IQ`); I did not read the code to see whether a CW key-up is refused by anything else today. V/UHF "still refused" is from vu-exp2 and queue-audit (`PMR171_VU_CONFIRM` 0), not the code.
- Whether any HF key-up change fixes the power shortfall: not known (stated so). Whether the keyslot fix, FM close cap, kept frequencies after a restart and the web Run dialog work on a radio: not tried (stated so).
- The hop pair advice (update both radios) is from keyslot-fix's report, not a test.
- I read each report's main lines, not every line; the research-only reports (cat-unknown, exp-decode, stock-377-2/-5/-6) are one summary line.
- The post says the import "gives the same 34 channels the stock has": the report says the counts match sector 14's (34 in use, 33 named), not that every field was compared.

Tests: none run (text only).
