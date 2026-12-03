# ui-tidy report

- Item 1, arrows (main PENDING): the fonts the key line uses (P171_FONT_14, 14B) already hold ▲ ▶ ▼ ◀ (extra code points 0x25B2-0x25C0, all text fonts but 53b); the ASCII came from `firmware/uikeys/uikeys.c`'s bar_list "^v" and bar_modes ">". Now "▲▼" and "▶", as the mockup's drawBar. No glyph added: about 4 flash bytes (UTF-8 strings). test_uikeys checks both keys.
- Item 2, leftovers (fork 630456f7): Pmr171UiKeys_OpenModes and its orphan comment removed; the "MODE Key List" row and its help out of the menu, its ui_menu.c case and the now unused include gone; CONFIG_PMR171_MODE_KEYS kept as a placeholder so the scan items keep their menu numbers; the store's entry for 553 unchanged, its define says 553 stays reserved. uk_mode_preset, uk_mode_preset_of, UK_MODE_PRESETS and their two test checks removed.
- Docs: keys-plan.md, screen-plan.md, protocol.md already said no double press and no sideband hold on MODE (mode-menu-4); nothing to fix there.
- Next: picture checks, then the ARM build and make check test.
