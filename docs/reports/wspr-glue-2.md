# wspr-glue-2: WSPR's decode in short slices, its Modes row and dial, an SWD read of its timing

Brief `docs/briefs/wspr-glue-2.md`, branch `wspr-glue-2` here (from 2cae591) and in the fork (from e73b3a21).

1. **Short slices** (main 32c7bd1): `wspr_rx_step` now does a part of a pass's spectra or of one candidate a call, bounded by counts in `wspr.h`: 80 spectra, 30 coarse columns (17 bins each), 2 fine sync trials of a candidate's 48, 100 000 Fano cycles (Fano is now start, run and bits, so it resumes; `wspr_fano` wraps them). The drift search, the soft symbols and the hit (with its subtraction) are a slice each. test_wspr 108 passed, 0 failed (104 before): whole and sliced give the same 4 hits, and four new checks bound each slice's spectra, columns, fine trials and Fano cycles (`r->most`). The old check of "candidates + 2 or 3 calls" became "at least candidates + 2", since a candidate now takes about 35 calls. Host, this machine: before, the longest slice 85 to 94 ms of a 353 to 373 ms decode (7 calls); after, 2.0 to 2.4 ms of 291 to 325 ms (167 calls). Longest by kind, ms: spectra 2.0, coarse 2.4, drift 1.5, fine 2.3, soft 1.1, hit (subtraction) 1.4. A fine trial is 1.2 ms on the host, 48 a candidate: the fine search, not the coarse sums, is most of a candidate's time.

2. **Modes row and dial** (main ad065e3, fork 78e8819e): `UK_MD_WSPR` is bit 10, `UK_MODES` 11, the row after FT8; right on it opens `UK_P_M_WSPR`, FT8's one "Settings" row (nothing else of FT8's panel applies). Id 523 is 7 for it, and USB with 7 reads back as WSPR; hold MODE (side flip) is refused as on FT8. The fork's mask default and top are 0x7FF; a mask stored by an older image keeps WSPR off in the MODE press list, as FreeDV was. Entering WSPR sets USB and, when the dial is in a band of the list, that band's WSPR dial (`uk_wspr_dial`, a table by `uk_bands` index). Dials as built, kHz: 160 m 1836.6, 80 m 3568.6, 40 m 7038.6, 30 m 10138.7, 20 m 14095.6, 17 m 18104.6, 15 m 21094.6, 12 m 24924.6, 10 m 28124.6, 6 m 50293.0, 2 m 144489.0. None on 60 m (5287.2 is outside the list's 60 m, 5330 to 5410) or 70 cm; 2200 m and 630 m aren't in the band list. test_uikeys 9185 checks, 0 failed (count, row, panel, 523, dials, the side refusal). The glue's dial step has no host seam; it builds in the ARM image only.

3. **SWD read** (main e82c51e, doc row 2 commits on): `tools/swd/run.py symbol ELF [--sym NAME]` reads one variable by name, address and size from `arm-none-eabi-nm`, word-aligned RAM, at most 64 words, twice 1 s apart; only `init`, `mdw`, `sleep`, `shutdown` (no halt, write or reset). `pmr171_wspr_time` is the default and is printed field by field (a line when wall_worst_ms passes 6000); both reads go in the record. `diag_symbol` now shares `nm_symbol`. `tools/swd/test_run.py` rc 0. Row in `docs/device-runs.md`.
4. Not done (calls): the arena high-water and the decode's static RAM. The arena is still 222 492 B (test_wspr); `struct wspr_rx` grew by about 60 B (the candidate's place and `most`).

Checks on main b5ba4a9 with fork 78e8819e: panelsim `check.py` 30/30 scenes, 0 host warnings, 0 new fork warnings; ARM `tools/build-uhsdr.sh firmware-pmr171-rx` rc=0, 0 errors, 37 warnings (as before); its layout, EEPROM and pins checks ok. Last call's output (make check test, ELF, bank 1 free, symbol dry run), as printed:
    si5351: ok (0 failures)
    0
    uikeys: 9185 checks, 0 failed
    test_wspr: 108 passed, 0 failed; arena 222492 B
    elf=/home/user/Work/pmr171-wt/wspr-glue-2/build/uhsdr/fw-i40h7.elf
    layout: bank 1 825564 B used, 91940 B free; sectors 8-9 0 B
    refused: /home/user/Work/pmr171-wt/wspr-glue-2/build/uhsdr/fw-i40h7.elf has no pmr171_wspr_time symbol (nm exit 0)
    record: /home/user/.claude/jobs/8d7d82b5/tmp/wg2-runs/20261202T211622Z-symbol.txt

Coordinator, 21:18 UTC: the lines above used the upstream `fw-i40h7.elf`. On the rx ELF `build/uhsdr/fw-i40h7-pmr171-rx.elf` (built 21:08 UTC): `pmr171_wspr_time` is there; layout ok, bank 1 804 304 B used, 113 200 B free; `symbol --dry-run` reads 11 words at 0x2403d308 twice, 1 s apart. The `make check test` run had ended by 21:16 with no failure printed; the merge check runs it on the merge.
    

Device run that settles the timing (owner's OK to flash; receive only): flash the rx image; Modes list, WSPR (dial goes to 10138.7 kHz on 30 m); set the clock; leave 4 or more even-minute slots, noting any key or screen lag; then `python3 tools/swd/run.py symbol ELF`: last_ms, worst_ms, wall_worst_ms, slice_worst_us (about 60 ms expected), hits.

Next: item 4; a faster `fine()` (1.2 ms a trial on the host, 48 a candidate, likely 1 s a candidate on the M7: the decode's total time, not its slices, is now the risk); the WSPR preset in SET's MODE row (left out, so stored masks keep matching); the device run above.
