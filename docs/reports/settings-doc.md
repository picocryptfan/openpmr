# settings-doc report

Docs only, branch settings-doc (base 3841afd1). Rows added to `docs/settings-app.md` §1, from the table's fields and help text and the setters in `pmr171_uiapps_glue.c`.

- Display 5 rows (TX carrier colour, frequency font, S-meter attack and decay, TX meter, Knobs follow TX); Transmit 4 (TX audio filter, SSB TX filter, AM TX filter, TX mutes line out); Receive 2 (dynamic tuning, smooth tuning); Modes 4 (CW keyer, AM/CW/Digital on Mode, FM and SAM on Mode, the five CW decoder bits); Position 1 (GPS sets the clock); Links 1 (CAT in sandbox); Radio 1 (Tuner state); System 3 (Model check, About info lines, Satellites). The hop row's range, step and default cells now carry the store's ranges and defaults.
- Rows marked "not known": none. Every range and default was read from the table, the store descriptor or the glue.
- Four lists paragraphs added at the end of §1 (HELD with its 11 fields and 2 bits, NOT_READ, touch-only, INTERNAL), each with why. The Dropped list no longer says the frequency font and S-meter attack and decay are dropped.
- Rows check: it compares §1 against the table one way only (every §1 row must be in the table); it has no "missing from §1" count. My scratch compare (outside the repo) found 45 of 243 parsed table rows not named in §1 before, and 17 after: those 17 are named in combined rows under other wording (CW decoder bits, the hop row, the clock, satellites), so none is missing in substance. 5 table rows are not parsed by it (CW pitch, CW threshold, FT8 station, Time: hour, Tuner accepts SWR); they were already in §1.
- Check line after the change: "110 rows of §1, 248 table rows, 270 UHSDR menu entries left, 0 store fields not traced, 0 failing" (was 89 rows).
