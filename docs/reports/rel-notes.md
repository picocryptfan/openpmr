# rel-notes: public text for test.9 (8 Dec 2026)

Branch `rel-notes`, docs only. Sources: reports of hidden-settings, st-pack, legacy-temp(-2), settings-doc, js8-hb, menu-out, swd-ours, and battery-colour from `origin/battery-colour`.
- `CHANGELOG.md`: test.9 entry (7 lines of changes). 1 TX-PENDING line (above the list, on the changelog entry's first item).
- `docs/public/release-notes-test.9.md` (51 lines): new, fixed, changed since test.6, install, not tested, known bugs, files. 2 TX-PENDING lines (headline; known bugs about the tuner and TX).
- `docs/public/facebook-post.md`: short post, five bullets, the three links at the bottom as 8.0 says. 1 TX-PENDING line (its first-line note names "TX lines" without the marker).
- `README.md` Status to Known bugs brought to test.9: 9 TX-PENDING lines (Status; Built: all that transmits, tuner, carrier and FT8 CQ, SWR trip; Known bugs: tuner, TX never keyed, TX power outside ham bands; What comes first). The GPS lines now say a GNSS module is fitted and sends data (from swd-ours), fix not known.
- Release body's source line and file names follow test.6's form; the zip is named test.9; the source archive commits are `<commit>` placeholders for the release script, not TX.
- Left out, with reason: dev-folder (no report and no `development/` folder on its branch, only a brief), tx-indicator (report's Done is the refusal table only; the glue and TX mark are not built), the stock's levels and the shut-off port (owner's decision pending in battery-colour), hw-unknowns row 11 (HW V4.0 reading, no user effect), the JS8 corpus's 20 other differing lines (parity report fixed them; the earlier finding is superseded).
- Not settled: battery-colour's checks were unfinished at its hand-back, so its colours are marked built, not seen on the radio. Whether the test.9 build includes the `battery-colour` branch, and the release date, are not known: the changelog entry says 2026-12-08 and lists the colours.
- Next: after the key-up tests, the coordinator settles each TX-PENDING line (`grep -n TX-PENDING`), checks the battery-colour merge, and drops the Testing-section note in the README ("Ready for test.8").
