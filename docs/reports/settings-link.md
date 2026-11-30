# settings-link: the menu, settings and keys from the link, on the radio, and CAT 0x54's region

Branches `settings-link`: here from cb0a30e (afd3a46 menuwalk, 597eff0 0x54 hook, f89d1ad docs, this report); fork from 453eb17f (f8ecbc8e glue, e060fcd1 build fix).

## Items
1. Menu walk and settings. Pure part `firmware/menuwalk/` (ids, menu order, wire kinds, change rules, SET_VALUE's step rule, push hash); host test `test_menuwalk` (new; one wrong expectation of mine fixed before the first commit). Fork `drivers/pmr171/pmr171_menu_glue.c` walks `groups[]` depth first, every MENU_ITEM, MENU_INFO, MENU_TEXT and group (separators and blanks left out). Ids: item = its menu number (434 RX Filter Model), info 0x8000+n, text 0xA000+position, group 0xC000+index; parent 0 the top. Value text: the handler's own string, drawn in render mode with `UiMenu_DisplayValue` silenced. Value, min and max: a probe in `UiDriverMenuItemChangeUInt8/UInt32/Int/Int16` (every on/off helper ends in UInt8), no pointer kept. One probe: number (text starts with a digit), list or on/off (0-1); none or several: list, text only, stepped but no SET_VALUE. Steps: the handler in value-change mode, one encoder step each, so its checks and side effects hold; SET_VALUE steps toward the target and stops at it, at an end, past it or after 1000 steps. Saved as the menu saves (at power-off). The screen's menu is redrawn after a link change.
   - TX-related (MF_TX, ERROR 7 while TX or the link's PTT is on): the whole PA Configuration group plus a list (TX Lock, TX Range, Region, TOT, mic/line/ALC/compression, PA bias, IQ TX balances, coupling, SWR threshold, tune power and tone, CAT PTT RTS, TX filters, power reductions). Hidden-now items and info, group and action kinds: ERROR 3.
   - Actions the link never runs (kind 5, ERROR 3): config backup and restore, codec restart, channel import, both serial EEPROM resets, Si5351 PLL reset, Twin Peaks run, RTC reset.
2. Pushes: once a session sent MENU_READ or SET_GET, 4 items every 10 ms are drawn and hashed; a changed one goes as SETTING with bit 1, only with 512 bytes of CDC room. A link's own change updates the hash, so it isn't pushed back. HELLO and a closed link stop them.
3. Keys: KEY maps to the stock key codes and is ORed into the scan before `keys_step`, so debounce, long press and channel mode are the panel's own. Press: down for debounce + 100 ms; hold: until release or 5 s; turn: added to the encoder count (+ clockwise, sign unconfirmed). Let go at once on control's end, HELLO or a closed link. A link-held LEFT or RIGHT is not the prompt's allow or refuse key (`Pmr171Keys_Physical`). Caps now 0xE4F (bits 10, 11).
4. 0x54: `cat_radio_ops.region` hook; the glue sets the menu's Region in the stock's numbers (0 all, 1-3 ITU; 4 AIR refused; Canada and US read back 2), never during TX, through `Pmr171TxPolicy_SetRegion`. Without a hook the old clamp stays (test_cat unchanged; no new host test for the hook). RX Filter Model default: `PMR171_RFPATH_MODEL_DEFAULT` from a per-model table (PMR-171 6, TBR-119 and Q900 unset), used for the variable and the config entry; menu help text updated.
5. Bluetooth (family, ids 492-494 in the menu, oproto on USART1): not done, out of calls. 492-494 are config ids with no menu entry yet, so the walk can't list them.
6. Docs: `docs/hardware-reference.md` gains the 0x54 line (beside the stock's region note; `docs/stock-firmware.md` has no 0x54 line) and the RX Filter Model default line.

## Choices
- Ids from menu numbers, not positions, so a backup restores to the same item across builds.
- TX-busy = UHSDR in TX or the link's PTT; UHSDR has no `ptt_req`.

## Checks (fork e060fcd1, here f89d1ad; the host checks ran on 597eff0's code, the same firmware tree)
- `make -C firmware check test` pass; hamlib 33/33; pytest 32 passed; panelsim 5/5, 0 new warnings; pinmap 4/4.
- `both`: bootloader 5, firmware 38 warnings. `firmware-pmr171` rc 0, 37 warnings (as the merge base, none from changed files), layout, EEPROM and full pin checks ok. negtest: 5 pin problems, as wanted. boot 4 warnings. rx 37.
- Flash and RAM growth: not measured (no base image built; RAM adds about 1.3 KB of push hashes).

## Device run would confirm
1. Settings view lists the radio's menu; values match the screen.
2. A step there shows on the radio's screen, and a menu change on the radio is pushed back.
3. Panel view: a press, a hold and an encoder turn (its sign); LEFT from the link doesn't take control back.
4. 0x54 from PC software changes Region; TX unchanged with Region Lock off.
5. A fresh unit switches receive filters with no menu visit.

## Next
- Opus xhigh review of the key and TX-related setting paths (render-mode side effects of every handler, the action list) before flashing.
- Item 5 (Bluetooth), a host test for the 0x54 hook, flash and RAM numbers against the base.
