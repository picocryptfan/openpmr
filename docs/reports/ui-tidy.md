# ui-tidy report

- Item 1, arrows (main 34ad695): the fonts the key line uses (P171_FONT_14, 14B) already hold ▲ ▶ ▼ ◀ (extra code points 0x25B2-0x25C0, all text fonts but 53b); the ASCII came from `firmware/uikeys/uikeys.c`'s bar_list "^v" and bar_modes ">". Now "▲▼" and "▶", as the mockup's drawBar. No glyph added: about 4 flash bytes (UTF-8 strings). test_uikeys checks both keys.
- Item 2, leftovers (fork 630456f7): Pmr171UiKeys_OpenModes and its orphan comment removed; the "MODE Key List" row and its help out of the menu, its ui_menu.c case and the now unused include gone; CONFIG_PMR171_MODE_KEYS kept as a placeholder so the scan items keep their menu numbers; the store's entry for 553 unchanged, its define says 553 stays reserved. uk_mode_preset, uk_mode_preset_of, UK_MODE_PRESETS and their two test checks removed.
- Docs: keys-plan.md, screen-plan.md, protocol.md already said no double press and no sideband hold on MODE (mode-menu-4); nothing to fix there.
- Host tests (main 34ad695, fork ui-tidy): test_uikeys 9199 checks 0 failed, test_uiapps 25556/0, test_uimodes 133/0, test_menuwalk ok.
- Item 3, pictures (panelsim against `node tools/mockup-shot.js`, by eye), no text fixed (call budget):
  - modes, modesdigi: the key line now draws ▶; rows and "now" match. The radio's strip has no clock and other values (the sim's).
  - digipage: Sideband "-" and AGC "I" against "USB" and "III" (the sim's values); ▲▼ now drawn. Left.
  - digimain, main: match but for the sim's data (frequency, step, S-meter).
  - linked: the bottom lines wrap differently; the radio's "The radio keys still work. Hold MENU for" loses "the apps." at the edge, the mockup's first line cuts "The radi". Left: wording to fit, next job.
  - ft8: 6 decodes against 11 (the sim's data); ◀▶ drawn. wspr: matches.
- Checks: panelsim check.py 36/36 scenes pass, 0 new fork warnings; mockup-shot rc 0, every scene drawn; ARM build firmware-pmr171-rx rc 0, 0 warnings; layout ok, bank 1 106684 B free; make -s -C firmware check test: MAKE-RC=0 ([exited with code 0]).
- Branches pushed: main ui-tidy, fork ui-tidy.
- Next: fit the linked screen's bottom text to the panel; decide whether the Modes list's press-list ticks (pmr171_mode_keys, id 553) still mean anything now no menu sets them.
