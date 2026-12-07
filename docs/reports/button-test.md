# button-test: report

File: `docs/button-test-2026-12-07.md` (85 lines, branch `button-test`). No device, no `openocd`, no code touched.
Checks: a script counted the rows per key against `map_main` (all 20 keys plus the knob's turn, press and hold have their press and hold rows; the knob has 3, every other key 2); the file is 85 lines (limit 90); every TX row (NUM hold, TUNE press and hold, DOT hold) says "skip: TX". The only other match of my TX word search was "any key stops it" on the scan rows.
Sources that disagreed:
- `uk_key_of_code` has no case for code 16, so the power key's table entry is never reached: this fits the owner's "short press does nothing" (item 12). Not fixed (brief: leave code alone).
- Code 10 maps to the knob (`UK_ENC`) only, so the table's `[UK_MENU]` entry is unreachable; MENU short acts as the knob press.
- BAND, SPLIT, NUM and DOT are not in the face labels the brief lists. BAND is code 3 (own pin PB2, mic A); SPLIT 9 and DOT 29 are face matrix keys named from the owner's taps; NUM exists only on the hand mic (codes 19-28). NR 11 and TUNE 14 are named from the mic's `#` and `*`. The checklist asks the owner to say which face key is which.
- `tools/swd/run.py key-code` works only on an image with `pmr171_keylog`; the sheet says what to do if exit 3.
Next: run the sheet with the owner, then fix code 16 in `uikeys.c` from what it shows.
