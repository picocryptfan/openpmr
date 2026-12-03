# noise-tools report (roadmap 14), noise-tools-2 to noise-tools-5

noise-tools-5 (3 Dec 2026): branches `noise-tools-5` in the fork (0be516ab) and here (27d60b3 code and test), both pushed, fork first. Item 1 done; item 2 not done (budget, and the DSP key's name: see Next). Earlier jobs: noise-tools-4 fork be2631d9, main 6dceb64 and 7bb92cc; noise-tools-3 fork e483f34e, main d3dc65a and 9e877ce.

1. **NB** (fork 73f07889, a873576a): UHSDR's LPC blanker in `pmr171_nb.c`, count `pmr171_nb_pulses`; 6, 12 and 24 kHz frames (not FM). `test_nb` PASS (48 rows).
2. **NR choice** (fork bf6df7fd): spectral or leaky LMS NR, row 563. `test_lmsnr` PASS (4).
3. **Manual notch width** (fork 9a203cbb, main dbd71cc): row 648, 10-600 Hz, default 80. `test_notch` PASS (18).
4. **PEAK** shows as TONE (UHSDR's encoder-set band-pass); the stored id and CAT's RXP_PEAK stay.
5. **NOISE_STATE 0xA9, cap bit 24** (noise-tools-3): flags (NR, NB, auto notch, manual notch, TONE), NR type, NB pulses, notch Hz and width; sent after HELLO, on taking control and on each change (the count at most once a second). Version stays 1.3 in the doc.
6. **Menu items** (noise-tools-3, -4): DSP NR Type, DSP Notch Freq (200-5000, step 5), DSP Notch Width (10-600, step 10), DSP Mode (the DSP key's six states, through `UiDriver_UpdateDSPmode`), DSP NB, DSP LMS Gain (row 564), DSP NB Time (row 565), all reached by SET_VALUE.
7. **Web app's DSP section** (main 6dceb64): NOISE_STATE decoded, changes by SET_VALUE; `node --test web/test/` 103 pass.
8. **The DSP panel on the radio** (noise-tools-5, fork 0be516ab, main 27d60b3): the DSP key's panel has 9 rows (UK_ROWS_MAX 6 to 9; 18 + 9 x 14 px fits between y 56 and the key bar): NR type (DSP NR Type), NR strength (RXP_NR, as before), NB on/off (DSP NB), NB threshold (RXP_NB) with the live pulse count beside it, redrawn at most once a second while it moves, auto notch, manual notch, notch Hz (DSP Notch Freq), notch width (DSP Notch Width), TONE. The three on/off rows step the DSP Mode item to the state that turns them on or off (auto notch keeps NR as it is: NR+NOTCH or NOTCH; off goes to NR or OFF; manual notch and TONE on are their states, off is OFF). Each row goes through its menu item's own handler (`Pmr171Menu_ModeSet`), so `noise_poll` pushes NOISE_STATE as for a menu change; NR strength and NB threshold aren't in NOISE_STATE. `Pmr171Menu_ModeSet` now stops when a step goes past the value (DSP Mode skips a state the radio can't run now). **AFC** left out: no setting yet. The rows are the same in every mode (no per-mode copies).

**Rows in the store**: 563, 564, 565, 648; `EEPROM_FIRST_UNUSED` 649. No store format change.

**Tests** (run on the tree committed as main 27d60b3 with fork 0be516ab, just before the commits): test_uikeys 12302 checks 0 failed (DSP rows 4 to 9 and a new block: labels, sources, menu items, notch ranges; the new enum names don't build on the old code), test_menuwalk ok, test_oproto 0 failed. Syntax check (`-fsyntax-only`, `make -B -n` commands, full image and `-DPMR171_RX_ONLY`): pmr171_menu_glue.c, pmr171_uikeys_glue.c, uikeys.c ok, no diagnostics.

Listen for (the owner, by ear): spectral NR (type 0) at 160 and 100 a gurgling floor, LMS (type 1, gain 50) steady; the NB count climbs with ignition or fence noise and sits still on a quiet band; the manual notch takes a carrier out with only its width around it.

## Next
- Not run (the build lock): `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, `check-pmr171-layout.sh`, panelsim, `make -s -C firmware check test`, on fork 0be516ab and main 27d60b3. Panelsim may need `pmr171_nb_pulses`, `pmr171_nr_type` and `pmr171_notch_bw_hz` in `tools/panelsim/main/stubs.c` if those files aren't in its build (not checked).
- Item 2: the panelsim scene `dsp` (DSP panel over the main screen, a made-up pulse count of 37): add to `UI_SCENES` in `main/sim_main.c` and `MAIN_SCENES` in `check.py`, a branch before `digipage` pressing the DSP key with `Pmr171UiKeys_Event(false, <the DSP key>)`; `firmware/keys/keys.h` has no `KEY_DSP`, so find the DSP key's name there first.
- On the radio: the panel's rows against the menu items, the count moving with NB on, and that a DSP Mode or NB change from the app redraws the main view's DSP box.
- Per-mode copies of rows 563-565 and 648; PEAK following the CW pitch, if the owner wants it; a host test of the spectral NR; the owner's ear in phase C.
