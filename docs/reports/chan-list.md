# chan-list: the channels list on BAND hold, the filter byte, the scan's channel ranges

Main e10f4c6 (code), fork 33858120 (glue). No ARM build here (the coordinator builds the fork); no device calls.

## Items
1. The list (e10f4c6 `firmware/chanui`, fork 33858120 `pmr171_chanui_glue.c`). BAND held opens it: on the channel in use, or in VFO mode on the first empty one. UP, DOWN (held: repeat) and the knob move, wrapping. MENU on an empty line: the name entry (MENU skips it), then it stores frequency, mode, filter path, split, both tones and power, and stays in the list. MENU on a used line: channel mode (enter from VFO, recall from channel mode). RIGHT on a used line: its menu, opening on "Save over" (the list's menu only; it and Clear ask once more; save over keeps the name), then TX/RX tone, DCS, offset, power, skip, name, clear. LEFT or BAND held closes it from any depth: back to the VFO, or to the channel in use, recalled (the list may have edited or cleared it; cleared: the next in use, none: the VFO). A/B (`CUI_K_AB`): the VFO, from the list and from channel mode.
2. The filter byte: the stock record's 0x32, a u16, ours 0x56 (`chan_record_t.filter_path`): UHSDR's filter path index, the same numbering the stock uses (docs/stock-firmware.md, medium). A save writes `ts.filter_path`; a recall applies 1-86 when UHSDR allows it in the channel's mode (as the BW key would), else keeps the mode's filter. A stock-written channel reads its saved path the same way; an erased 0xFFFF, 0 or a path not allowed in the mode reads as the mode's filter. Leaving channel mode puts the VFO's path back.
3. Scan ranges: SET's Scan range 1 (two channels, ids 555-556, either order, clamped) bounds a memory scan from VFO mode (the row's help says VFO mode; channel mode scans them all); 2 scans the channels from VFO mode; 0 the band. Priority channel (560): `scan_set_priority` with that channel when it is in use, band or memory scan. The four rows lost their " *" (`firmware/uiapps`).

## Tests
`test_chanui` 0 failed (new `t_list`, `t_filter`, `t_scanrange`; `t_mode`, `t_store`, `t_menu` now enter channel mode through the list: their old BAND-hold-enters and BAND-hold-leaves checks encoded the old key and were rewritten to the agreed one, A/B for leaving); `test_scan` 0 failures, `test_uikeys` 7269 checks 0 failed, `test_chanstore` 0 failed, `test_memmap` 0 failures, `test_uiapps` 25443 checks 0 failed, all on e10f4c6 plus its one-line follow-up in the same commit. panelsim: see Checks.

## The list's look (for the mockup job)
Black ground, full screen (the main view hidden as our apps screens do). Top row: "CHANNELS" in P171_FONT_14 white at the left; "T tone  D DCS  S split  K skip" in P171_FONT_13 grey at the right. 14 lines of 14 px from y 18, P171_FONT_13: number right-aligned at x 34, name at 40 (empty lines "(empty)" in grey), frequency in MHz to 10 Hz right-aligned at 214 (145.50000), mode at 222 (USB, LSB, CW, CW-L, AM, FM, WFM, DIG, PKT, DMR), markers at 266 in yellow in three fixed slots ("T S K"). The selected line white with black text, kept mid-screen. Bottom line at y 222: the hint ("MENU go to it  RIGHT its menu  LEFT close" or "MENU save the VFO here  LEFT close"), the name entry with its cursor inverted, the menu item, the confirm question, or a refusal.

## Checks
Host tests as above, on e10f4c6. panelsim `check.py` not run: the merge check had no DONE line after a 4-minute wait (2 Dec 2026), and the brief allows it only after. The chanui glue is not in panelsim (`Pmr171ChanUi_*` are stubs); `firmware/uiapps` is, so the coordinator runs check.py once for the four rows' lost star.

## Next
1. Coordinator: ARM build of fork 33858120 (the glue is not built on the host).
2. A/B is not routed to the list or channel mode: no key code is A/B in channel mode (`uk_chan_codes`); the knob press is not routed either (KEY_AF stays UHSDR's). Both need a routing change the owner agrees to.
3. While the list is up, keys outside `uk_chan_codes` (MODE, BW, AF, PA, RF) still reach UHSDR; a TX with the list up is not drawn (draws wait for RX).
4. Device: BAND hold opens the list; save, pick, menu, close; a stock-written channel's filter comes back; a two-channel scan and the priority channel.
