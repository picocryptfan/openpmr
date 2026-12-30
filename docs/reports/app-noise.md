# app-noise: the app's NR, NB, notch and TONE controls did nothing on a real radio

Branch `app-noise`, from `stock-day` be3340e5b, with its later 78 commits merged in at 824feabaf (one conflict, `firmware/Makefile`: both sides kept). Draft pull request #562. No radio was used: everything here is from the code, host tests and the demo.

## Why

The app looked for UHSDR's old menu names ("DSP Mode", "DSP NB", ...). The radio has listed only its settings table since that
menu went (6 Dec), under other names, and had no row at all for the DSP state, NB on or off and the notch's frequency. The demo
still had made-up items with the old names, so every test passed.

## Done

1. **The radio** (af9bc0404). Three rows on the Receive page, each reading and setting the DSP panel's own value through its own
   calls (`Pmr171Menu_ModeGet`, `Pmr171Menu_ModeSet`), so there is no second copy:

   | Row | Id on the link | Stored in |
   |---|---|---|
   | NB | 0x1041 (key number 65, no store id of its own) | `DSP_MODE` (160), as before |
   | DSP mode: off, NR, auto notch, NR and auto notch, manual notch, TONE | 0x1042 (key number 66) | the same |
   | Notch frequency, 200-5000 Hz | 0x4164 (its own store id, 356) | `MANUAL_NOTCH`, as before |

   Refused as busy (ERROR 7) while transmitting or with a PTT asked for. In FM a change of DSP mode is refused with words (ERROR 3).
   A change at the panel is pushed by the table's own scan. The held ids 638-643 were not needed; 65 and 66 are in `codes.md`.
   TONE's frequency has no row: the panel can't set it (only the stock's CAT 0x20 can).
2. **The app** (the commit "The app finds its settings by the radio's own ids"). One list, `ROWS` in `web/oproto.js`: id, name, and UHSDR's old name for an older
   radio. The DSP section, the front panel's NR and DSP keys, NR strength and NB level (both new in the section) work and follow
   changes made at the radio. A control whose row is missing is greyed out, with one line. When the radio takes another value,
   the page says which (in CW, the manual notch for the auto one, as at the panel).
3. **The same fault elsewhere**, held now by `web/test/rows.test.js`, which reads `settings.c` itself:
   - NavTex, DSC, Hell and APRS: the page looked for the item "DECODER", which the radio no longer has, so the whole section
     stayed hidden. It now follows the Mode row: one DSC (the radio picks HF or VHF at 30 MHz), and no "off" (another mode turns it off).
   - WeFax stations: "WEFAX LPM" is "WeFax lines/min" on the radio, so picking a station ended in an error after tuning.
   - Old backups: "low voltage shutdown", "save out-of-band freq." and "fm deviation" led to ids 0x4000 too high; the first two were left out as missing.
   - Found by the older tests once the demo had the radio's rows only: the Text page's "set Decoder to" line, and "Read N settings in 0 groups", which a radio with the table alone would show.
   - Olivia, the tuner, the FT8 station, the TX timer, Region, the APRS beacon and the A-CALL slots were right; they are held too.
4. **The demo** lists the radio's table and nothing else. The old made-up tree is in `web/test/fixtures/old-tree.js`, for the
   tests of older radios only.
5. **Settings files and backups.** Each row is saved once. A restore sets DSP mode while the radio is out of FM (before a Mode
   that goes to FM, after one that leaves it). The setting map (`docs/settings-map.md`) names none of the three. Known and left:
   a file with NB on at level 0, put on a radio with NB off at level 0, ends at level 6, as at the panel.
6. **Docs**: `docs/protocol.md` (0xA9), manual pages 4 and 8, `docs/settings-app.md`, `development/hidden-settings.md`, `web/README.md`.

## Tests

- `test_dsprows_glue` (new) 50 checks; `test_settings` 6467276; `test_menuwalk`, `test_uiapps`, `test_preamp_glue`: 0 failed, on 824feabaf. Nine more that use the table or the glue: 0 failed, before that merge.
- `armsyn.sh` since `stock-day` on 824feabaf: 17 files, 0 errors. No firmware build.
- Each of 17 mends undone in a copy: its test ran and failed, all 17.
- The whole web suite on 806cf464b: 1087 passed, 0 failed; `tools/web-smoke.js` on it: all passed. On the merge, 824feabaf: seven of its files (rows, noise, settings, settings-table, settings-rows, pages, send), 75 passed, 0 failed; the whole suite was still waiting its turn and was stopped.
- The DSP section drawn in the demo at 1280 and 390 px: nothing past the edge.
- Not run: panelsim, the layout check, cargo (`app/link` reads `web/settings-table.js`), the full host suite.

`tools/settings-rows-check.py` on 824feabaf: 0 failing.

## On the radio

1. In USB, in the app: NR on. The DSP key's panel on the radio shows NR on, and the sound changes.
2. NB on: the panel shows it, and NB level reads 6 if it was 0.
3. Manual notch on, 1000 Hz: the panel shows 1000 Hz. Change it at the panel: the app follows.
4. FM, then NR in the app: "NR, the notches and TONE don't run in FM."
5. Mode NavTex: the Text page's decoder list is there.
