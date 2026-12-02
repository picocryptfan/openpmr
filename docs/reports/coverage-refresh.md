# coverage-refresh: the coverage table's status column, 2 Dec 2026

Brief `docs/briefs/coverage-refresh.md`. Docs only: `docs/coverage.md` (status cells and the counts line) and this report; replaces the 30 Nov report of the same name.

Counts (77 rows): 30 Nov line said done 0, built 17, in progress 0, planned 47, not planned 13. New: done 0, built, untested on the radio 19, in progress 8, planned 41, not planned 9.
Counted by the status cell: ends in "not planned" = not planned; else contains "in progress"; else contains "built"; else planned. The same count on the old table gives 0, 21, 0, 47, 9, so the 30 Nov line's 17 and 13 did not match its own rows. By the same count, planned fell 47 to 41, built 21 to 19 (rows that said "planned; ... built" now say in progress, JS8Call joined built) and in progress rose 0 to 8.

Rows changed (row: old, new, evidence):
- CW trainer (Koch): planned, in progress; Koch generator, grading and the web trainer built, no radio sender (cw-text).
- typed CW, send queue: planned, in progress; queue on the host and in the web app, keyer glue not built (cw-text).
- QRSS beacon: planned, in progress; timing built on the host, glue not built (cw-text).
- RTTY: UHSDR; planned, in progress; our encoder host-built (cw-text), T9 set (t9-text-2).
- JS8Call: planned, built, untested on the radio; js8-host, js8-rx, js8-screen, js8-link, js8-tx, js8-web (all merged).
- AX.25, KISS TNC: "built, not yet on the radio", built, untested on the radio; the table's own word, same meaning (kiss-tnc, kiss-fix).
- APRS on air: dropped "send planned" and "glue next", added beacons and sending (aprs-tx, aprs-tx-fix) and the web station list and Mic-E (aprs-fix); status word unchanged.
- logging, ADIF: planned, in progress; web app's log, ADIF 3.1, duplicates built (web-log); radio log, park reference, POTA export, self-spot not found in `web/log.js`.
- repeater directory import: planned, in progress; memories over the link and CSV import built (scan-memories).
- firmware update with rollback: planned, in progress; stick update traced, `tools/make-update.py` (usb-update); no rollback.
- settings and channel backup: planned, in progress; web backup and checked restore (channels-proto, settings-proto).

No row is "done on the radio". Our image has run on the radio (panel-diag-run, 1 Dec: screen, spectrum, waterfall; no sound; rx-fix 1 Dec is static only), but no device record shows a table row's feature working. The counts line now says so, replacing "nothing of ours has run".

Could not settle:
- The lead paragraph defines "in progress" as "a branch or brief is running"; the brief asks for it where part is built, so I used it that way and left the definition.
- I did not open the web app's tests or run any; "built" rests on the reports and merge commits. Rows left "planned" were not searched beyond findings, the reports' names and `grep` of their lead lines: FT2, FST4, WSPR, SSTV, CTCSS/DCS/DTMF, USB audio and the display rows may have partial work I did not find.
- A device record for the web app against a real radio does not exist; the web rows stay untested on the radio.
