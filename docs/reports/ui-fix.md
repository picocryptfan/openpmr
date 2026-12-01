# ui-fix report

Branch `ui-fix` in both repositories, from `key-codes` (main `ae96a97`, fork `6e570c82`).

## 1. One job per press
- Cause: `Keypad_Scan` handed UHSDR the stock key codes as its raw key bits, and `UiDriver_IsButtonPressed` reads those bits as button numbers. Code 10 (MENU and the knob press) is `BUTTON_F1_PRESSED`, UHSDR's menu, so every press opened it, past the button mask; every other code also reached the button with its number. Fork 8327f435: the raw bits are now the masked buttons.
- Channel mode also took every event, on the main screen too: AF held ran our VFO/MEM and channel mode, up and down held ran our fast step and the band scan. Now `uk_route` (main 575c125) sends each event to one handler: our map on the main screen (but AF held, which opens channel mode, as the stock's), channel mode while it owns the keys, UHSDR's buttons only while its menu is open.
- Host test `test_uikeys` `test_route`: each code 0-31, short and long, in each of the four states, reaches at most one handler, the main screen's mapped keys exactly one, UHSDR none on the main screen; code 10 short steps, long opens the menu. 633 checks, 0 failed. It passed on its first run: the bug was in the glue, which the host test can't link.
- Default chosen: up and down held on the main screen tune 100 steps (the stock's fast step); channel mode's band scan from the VFO screen is not reachable from the panel until a key is given to it.

## 2. No flashing
Not started.

## Next
Item 2 (band list, step underline, typed frequency, value changes, waterfall; a fill count in panelsim).
