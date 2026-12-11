# rel11-prep-2: test.11's draft text brought up to merge 25 (11 Dec 2026), not published

Brief `docs/briefs/rel11-prep-2.md`, branch `rel11-prep-2`. Text only, no tests run; no tag, release or master push. Sources: STATUS.md's merge 20-25 entries, `docs/reports/` (radio-check-7 to -11, dial-fix, -2, -3, link-keys, encoder-fix, spkamp-tx, stock-377-7) and `origin/radio-check-12:docs/reports/radio-check-12.md`.
- `CHANGELOG.md` test.11: three new bullets (the restart frequency fix; tuning by the app, CAT and keypad, with the Hamlib rows; the app's knob, knob press, key reply, first turn, RIT/XIT) before the Clock bullet; a speaker-amp sub-bullet under the HF key-up (not keyed); the mode-frequency bullet now tried across a restart (radio-check-7).
- `README.md`: a works bullet for radio-check-7 to -12; built-not-checked loses "mode frequencies across a restart" and gains one bullet; known bugs: the test.10 frequency loss, the slow first knob turn, the FT8 line, the store lines (layout 3 valid, settings sector 10 valid).
- `docs/public/facebook-post.md`: test.11 draft gets the frequency fix, tuning and app-knob paragraphs, the restart on mode frequencies, the speaker amp.
- Left out as developer-only: settings-read, store ids 826-873, symbol length, stock addresses, release-files, `encoder-first` counters, the wear figure, the linked view's recommended default (asked, not decided).
Unsourced or single-source claims:
- Keypad entry keeping the mode and moving the band memory: from dial-fix-3's report (rows run by the agent); no radio-check row tried it, so it says not tried on the radio.
- "A frequency already saved divided stays until you tune that band": from radio-check-9 (memories still quarters after restarts); the band-list case rests on STATUS's note, not a row read in full (radio-check-10 row 4 was cut off in my read).
- The cause of the slow first turn: not known (STATUS infers the linked view closing; not measured). The text says known limit, cause not known.
- "Before, the app's frequency set moved the dial only": dial-fix report; "TX range, SWR trip, power by frequency" go by the frequency in use: dial-fix item 1 via STATUS, not read in the code.
- The radio's own knob in the first-turn case: encoder-fix says it is likely the same; marked not tried.
- Dates for the date and download link in the three files are still placeholders; README's Status paragraph still says test.10.
Next: none for this job; at publish fill the date and links.
