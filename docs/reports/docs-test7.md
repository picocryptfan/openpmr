# docs-test7 report

Branch `docs-test7` (base f0e7d73a), docs only, 14 calls. Sources: CHANGELOG test.7, checklist 8.0, the ten job reports, `docs/test-plan-2026-12-07.md`. Every line the owner's TX tests decide ends in `<!-- TX -->`.

- `README.md`: test.7 as the latest (Status says it is the first build that can transmit, untried on the air); the built-not-checked list gains the TX path, the `.` carrier and FT8 CQ, the S-meter on the radio's calibration (not checked against a known signal), ABOUT and GPS, battery and seconds, power key, NR, the calibration read; the "what comes first" list reordered; known bugs reworded (S-meter, DSP, Apps grid, tuner off, auto-call, GPS module unknown). "What works" untouched: nothing in test.7 is shown on the radio by a report. Marked TX lines: 7.
- `docs/public/facebook-post.md`: hold note at the top changed to wait for the TX tests; title and version to test.7; a paragraph of what is new; the TX paragraph and the TX Lock sentence rewritten. Structure kept. Marked: 2.
- `docs/tester-guide.md`: title to test.7; the FW-NEW.bin size and hash replaced by a pointer to `firmware/SHA256SUMS` (the test.7 hash isn't in the repository; fill it in or keep the pointer); TX Lock section with first key-up steps (lowest TX and tune power, TX timer on at 40 to 60 s from the test plan, PTT first, how `.` ends), the tuner off, auto-call empty, FT8 MENU CQ, the "No calibration found" refusal; known issues updated. Marked: 6.

For the coordinator after the TX tests:
- Settle each marked line (`grep -n 'TX -->' README.md docs/public/facebook-post.md docs/tester-guide.md`) and delete the markers. Move test.7 items to "What works" only if the owner saw them.
- Tester guide: "TX timer on, 40 to 60 s" comes from the test plan T0, not a report. The guide says the S-meter needs a known-signal check; the CHANGELOG says the same.
- If TX Lock default changes to off (test plan, Monday), the TX Lock section and the post's TX Lock sentence change.
- The README says test.7 is on the Releases page "once it is published". Fix when it is.
