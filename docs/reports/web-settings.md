# web-settings report

Branch `web-settings`: main from d000127, fork `web-settings` pushed at f124df22 (unchanged). Opus high, 2 Dec 2026.

- Settings on the radio's own pages: 40 (SET 21 with scan, the modes' panels 16 distinct, FT8 3). The web app reached the 30 with item ids before, through the whole-menu tree only, none grouped as the radio groups them; now all 30 also sit on their radio page. 10 have no item id. Full list: `docs/settings-map.md`.

1. Table: `docs/settings-map.md` (this docs commit): SET page, each mode, quick panels, the menu items no page shows, counts, what an id would take.
2. Web app: `be2f616`. `web/settings.js` gains `PAGES` (SET, SET: scan, CW keyer, LSB and USB, AM, FM, RTTY, PSK31, FT8, JS8, FreeDV, as `ua_rows` and the uikeys panels have them) and `Settings.pages()`, which finds each row's item in the read menu by label (ids are fixed only for a build); `Settings.refresh()` reads one item again. `web/settings-ui.js` draws the pages above the whole menu, each row with the menu's step and set controls and the menu name on hover, rows with no id shown dim with why; a refused change reads the item again and shows what the radio holds; every copy of an item updates. New `web/test/pages.test.js`, 5 tests (stub link with the fork's labels, and the demo): page order and label matching, TX lock and TX range flagged TX, no-id rows; SET_GET read, SET_VALUE and SET_STEP to the row's own id, a step past the end shown as stored; a refused value then SET_GET shows the radio's; reading sends no set (TX lock and range untouched); the demo's Backlight found as Brightness.
3. No id given: none of the 10 is only a table entry and a host test (each needs a `CONFIG_` enum, a menu row and a `UiMenu_UpdateItem` case, or a value behind it first). Fork and `firmware/` unchanged, so no host tests run.

Defaults: matching by label without case, first match; a row whose label the radio's menu lacks shows "not in this radio's menu". Two matches are guesses not seen on the radio: rxpanel's AGC (I-V, OFF) as "AGC WDSP Mode", and the FreeDV submode and level as the debug menu's "FreeDV Mode" and "FreeDV Squelch threshold".

Checks on be2f616: `node --test web/test/` 79 of 79 pass (pages 5). No ARM build, no device.

Docs out of date: none known; `web/README.md` not checked for a settings section.

Next: on a radio, read Settings and check each page row lands on the right item (the two guesses first); then, if wanted, menu items for key labels, linked view, apps shown, clock and tuning step in the fork (settings-map.md, last section).
