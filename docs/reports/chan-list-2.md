# chan-list-2: A/B back to the VFO, the knob press in the list, the list keeps its keys

Main 07d79cd, fork b03ff6ae (`pmr171_chanui_glue.c/.h`, `pmr171_keys_glue.c`), branch `chan-list-2` in both, from chan-list (b963051, 33858120).

## Items
1. A/B press: code 12 is now `KEY_AB` (`firmware/keys/keys.h`) and in `uk_chan_codes`, so in channel mode and in the list it goes to chanui as `CUI_K_AB` (to the VFO, as chan-list built it). The glue maps only the press; A/B held in channel mode or the list does nothing, as before (code 12 is not one of UHSDR's buttons, so it reached nothing there). On the main screen A/B stays ours: press swap, hold copy A to B. Tests: `test_uikeys` (route in CHAN and LIST, main-screen swap and copy unchanged), `test_chanui` `t_mode`/`t_list` A/B checks from chan-list.
2. The knob press: it is MENU's code 10 (`uk_key_of_code`, keys_map.c), one key to the radio, so in the list it already does what MENU does. Nothing to route; AF held outside the list stays mute (`test_uikeys` check unchanged).
3. The list keeps its keys: new `UK_S_LIST` (appended to the who enum) when `Pmr171ChanUi_ListUp()`; `uk_route` sends its codes to chanui and every other code, press or hold, nowhere; `uk_uhsdr_mask` gives UHSDR none. Channel mode without the list is unchanged (other keys still reach UHSDR). TX with the list up: the tick reads `ts.txrx_mode` only; the list closes through chanui as BAND held closes it from any depth (same `list_close` LEFT uses), the main view is shown again so the TX screen draws, and the close's recall or VFO restore waits for RX, so nothing retunes during TX. Tests: `test_uikeys` all 32 codes, press and hold, in LIST. The glue part is not host-built: the device run checks it (below).

Default chosen: the close's recall is held until RX (a recall during TX would retune the transmitter).

## Tests (on 07d79cd with fork b03ff6ae)
`test_uikeys` 7339 checks 0 failed (was 7269), `test_chanui` 0 failed, `test_uimodes` 109 checks 0 failed. No ARM build, no panelsim, no full suite (brief). `Pmr171ChanUi_ListUp` is called only from `pmr171_keys_glue.c`, which panelsim does not link, so no stub.

## Device run should check
1. Channel mode: A/B press goes to the VFO you left; A/B held does nothing. VFO mode: A/B press swaps, held copies A to B.
2. List up: knob press and MENU pick a used line and save on an empty one; A/B press closes it to the VFO.
3. List up: MODE, BW, AF, PA, RF, digits, press and hold: nothing changes (mode, filter, mute, power, attenuator).
4. List up, then PTT (owner present, their OK): the list closes and the TX screen draws; on RX the channel in use is recalled (or the VFO), the main view whole.

## Next
1. Coordinator: ARM build of fork b03ff6ae (glue not host-built) and the full suite and panelsim in the merge check.
2. Device rows above.
