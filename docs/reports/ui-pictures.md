# ui-pictures: the apps grid and the mode screens beside the mockup

Branch `ui-pictures`, base dcb187a. Host only: no fork or firmware change, no device, no ARM flash build. Pictures are in `build/panelsim/` (gitignored): `cmp_<scene>.png` (mockup left, panelsim right) and `cmp_all.png`; scenes apps, set, links, vswr, linked, text, ft8.

## What was added
- `tools/panelsim/mainbuild.py`: the real `pmr171_uikeys_glue.c`, `pmr171_uiapps_glue.c`, `pmr171_uimodes_glue.c` and the portable `uikeys.c`, `uiapps.c`, `uimodes.c` now build into the main sim (the two glues with `-DPMR171_CAT` so the link state is read).
- `tools/panelsim/main/scene.c` (new): stubs for the link state (`sim_link_bits`), FT8 decodes (six made-up) and clock (fixed 12:34:07.5 UTC), the CAT panel getters; `HAL_GetTick` now returns `sim_ms` (advanced only by the new scenes).
- `main/sim_main.c`: `ui_scene`. Apps: hold MENU through `Pmr171UiKeys_Event`, then the real key path. Text: CW 7.030 MHz, made-up text through `Pmr171UiModes_Char`. FT8: USB 14.074 with `pmr171_ft8_mode` 1. Linked: USB link in control. Each runs the main loop plus `Pmr171UiKeys_Poll`.
- `check.py` `MAIN_SCENES` and `compare.py` `SCENES` gain the 7 scenes (each must draw 3000 pixels, no colour manifest). `mockup-shot.js` renders the same 7 views (`view`, `home`, `mode` set in the page's state).

## Differences, per screen, most visible first (mockup vs panelsim)
Every screen: the clock at the strip's right (17:36 in the mockup) is missing (the sim has no RTC, so this may be the host only: check on the radio).
1. **Linked view**: the big frequency is about half the mockup's size (panelsim ~32 px centred, mockup full-width ~64 px); no S-meter and AF bars under it; strip lacks the mode ("USB") at its right; no key line at the bottom (only the note lines).
2. **Apps grid**: tile code (DMR, ACL...) is about half the mockup's size and not bold; the tile's number is smaller; the bottom shows the description only, with no key line (mockup shows it for the first 5 s after opening); the page text sits mid-strip, not right-aligned beside the clock.
3. **Text screen (CW)**: UHSDR's scope/waterfall draws over the screen: scattered white dots and a vertical orange line in the lower half, and "Spectrum: in a later image" sits where the mockup has a waterfall strip; the VFO line lacks "800 AFC +0 Hz" and the right-hand "S1"; the stats line says "No CW heard" (the sim has no decoder: data, not a bug); no key line at the bottom.
4. **FT8 screen**: UHSDR's scope dots and waterfall blobs are drawn over the list's right half and the lower half (x 200-320, from y 30 down), which the list does not clear; the "TX even: off" line and the key line at the bottom are missing; the QSO column says "Receive only" under "(none yet)" (mockup: "(none yet)" only); list data differs by design (made-up decodes).
5. **VSWR**: no slots line ("1 saved 2 empty ...") under the graph in panelsim, only the key line; the graph's frame and labels match in layout; the empty state shows "--" and "no sweep run" (mockup draws a demo sweep: data, not a bug).
6. **SET and Links**: the first run of these two scenes pressed number keys 10 and 12, which do not exist (the grid's number keys are 1-9), so both pictures showed the grid with "No app with that number on this page". Fixed in this commit (tiles 10 and 12 are reached with the knob, then a press) but the pictures were not looked at: view `cmp_set.png` and `cmp_links.png` first.

## Checks
First run, on the code before the SET/Links fix: `check.py` 16/16 scenes pass (the old 9 and the 7 new), main build 0 new fork warnings, 0 in panelsim's files. The run after the fix is in the hand-back message.

## Next
- Look at `cmp_set.png` and `cmp_links.png`, add their differences here.
- A fix job for the list above: items 1 to 4 first (linked frequency size and meters, apps tile text size, UHSDR scope drawing over the text and FT8 screens, the missing key and TX lines).
- The call budget (24) ran out; this job used 2 calls over it for the fix and its run.
