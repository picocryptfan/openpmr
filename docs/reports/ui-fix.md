# ui-fix report

Branch `ui-fix` in both repositories, from `key-codes` (main `ae96a97`, fork `6e570c82`).

## 1. One job per press
- Cause: `Keypad_Scan` handed UHSDR the stock key codes as its raw key bits, and `UiDriver_IsButtonPressed` reads those bits as button numbers. Code 10 (MENU and the knob press) is `BUTTON_F1_PRESSED`, UHSDR's menu, so every press opened it, past the button mask; every other code also reached the button with its number. Fork 8327f435: the raw bits are now the masked buttons.
- Channel mode also took every event, on the main screen too: AF held ran our VFO/MEM and channel mode, up and down held ran our fast step and the band scan. Now `uk_route` (main 575c125) sends each event to one handler: our map on the main screen (but AF held, which opens channel mode, as the stock's), channel mode while it owns the keys, UHSDR's buttons only while its menu is open.
- Host test `test_uikeys` `test_route`: each code 0-31, short and long, in each of the four states, reaches at most one handler, the main screen's mapped keys exactly one, UHSDR none on the main screen; code 10 short steps, long opens the menu. 633 checks, 0 failed. It passed on its first run: the bug was in the glue, which the host test can't link.
- Default chosen: up and down held on the main screen tune 100 steps (the stock's fast step); channel mode's band scan from the VFO screen is not reachable from the panel until a key is given to it.

## 2. No flashing (fork 70e434f5)
- Band list: opened, the whole list; a row move redraws only the two rows that changed, each drawn over in place (fills only above, below, left, right and between its two texts, never under a glyph).
- Typed frequency: printed over the big digits, then only the space right of and under the text filled.
- The strip (VFO, mode, filter, AGC, NR, PA), the step label and the VFO line's meter value: no clear first; spaces pad over a longer old text, fills only in the gaps.
- Step underline: already only its 2 px cells (old off, new on); unchanged.
- Waterfall: it never cleared to black on a scroll (each scroll repaints its window line by line); the black came from \`UiDriver_SpectrumChangeLayoutParameters\` clearing its lines at each mode or filter change. Under \`PMR171_BOARD\` the lines are kept.
- Not done: the panelsim fill count per change (the sim's main scene doesn't drive key events; out of calls). Not checked on the radio: all of item 2.
- Left: closing the band list still redraws the frame and spectrum once (what was under it); UHSDR's own \`UiDriver_DisplayFreqStepSize\` and frequency digits not traced.

## 3. main-view-4 leftovers
Not started (out of calls).

## Checks
Running: \`tools/job-checks.sh\` on main 575c125 (code; this report is docs only) and fork 70e434f5.

## Next
1. Read \`build/job-checks.txt\`. 2. Panelsim: a scene that opens the band list, moves a row and types a frequency, counting fills over 500 px per change. 3. Item 3. 4. Device: image with this branch; MENU and the knob short and long, AF held, the band list, a mode change with the waterfall running.
