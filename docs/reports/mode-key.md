# mode-key report

Job mode-key, 2 Dec 2026. Branch `mode-key` in both repositories. Brief changed mid-job by the owner (via the coordinator): hold MODE stays the sideband flip, no CW-R entry, every mode on the press list by default, the tick view lives in SET.

## Done
1. The press (firmware 4506303, 61d497f; fork d04e609f): MODE steps LSB, USB, CW, AM, FM, RTTY, PSK31, FT8, JS8 (`uk_mode_next`), skipping modes off the press list, no back step. FT8 and JS8 set USB and id 523 (FT8 keeps FT4, JS8 its last submode, `uk_mode_523`); every other mode sets 523 off. RTTY and PSK31 set DIGI and the submode. The radio side is `pmr171_modekey_glue.c` (through `UiDriver_SetDemodMode`, so each mode keeps UHSDR's filter; refused while sending or tuning, as before). A change during an FT8 send stops it through the FT8 glue's existing `send_tick` check (`FXR_S_MODE`); I did not change the send code.
2. Hold MODE: the sideband flip as today; in FT8 and JS8 it changes nothing and shows "No other sideband in FT8 or JS8".
3. The setting: config id **553** (`EEPROM_PMR171_MODE_KEYS`, UInt16, a bit per `uk_mode`, default 0x1FF, all on; `EEPROM_FIRST_UNUSED` now 554). SET has a "MODE key" row: every mode, SSB/CW/AM/FM, SSB and data, or "your own list" (any other mask, kept as is).
4. The tick view (pure, tested): `UK_P_MODES`, opened by `uk_modes_open`; knob and arrows move, MODE ticks (the last mode on can't be ticked off), MENU or the knob press closes. Its radio drawing is in the uikeys glue's list code ("Modes", "MODE ticks"), but nothing on the radio opens it yet.

Full `make -C firmware check test` on 61d497f: still running at hand-back (pid 3637385, log ~/.claude/jobs/8d7d82b5/tmp/modekey-checks.log); 25 suites passed so far, no FAIL lines. Not a pass yet. Tests: test_uikeys 7136 checks, test_uiapps 891, test_uimodes 107, 0 failed (on 61d497f). `test_mode_key` covers the step with skips, 523 on and off, the hold in FT8/JS8, the tick, the default. The main-map test row for MODE is unchanged (hold = sideband).

## Part 2 (job mode-key-2, budget 36): MODE twice opens the mode list
Firmware 30fd47d, fork 867c3380.
5. Double press (`firmware/keys`): `keys_double` after `keys_step_src`, only for the codes the view has a double action for; window `KEYS_DOUBLE_MS` 300 ms. A second press that starts within the window and lets go within it gives one `KEYS_EV_DOUBLE` and no short; no second press, another key, or the second press held past the window gives the first's short then; a held second press goes on to its long. `test_double` (test_keys): single after the window, double with no step, hold gives long, press then hold gives short then long, two apart give two shorts, another key gives MODE first, BAND immediate, the hand mic's MODE the same. Default chosen: window counted from the first release; a medium second press (300 ms to 1.5 s) gives two steps.
6. The list (uikeys): MODE's map entry has a double action (`uk_entry_t.d`, `UK_A_MODE_LIST`); `uk_double_codes` gives none in a list, panel, typed frequency or asleep, so MODE is immediate in the list. In the list the knob press or MENU picks (`UK_A_SET_MODE`, the glue sets it up as a MODE press: 523, DIGI's submode), held closes, MODE ticks. Key line: knob move, MODE tick, MENU pick. test_uikeys `test_mode_key` (the old "knob press closes" check now expects the pick, as the brief asks).
7. SET: the "MODE key" row's knob press or MENU opens the list (`UA_A_MODE_LIST`); left and right still step the presets. test_uiapps: the per-row loop sets the MODE key row with right instead of the knob press (that press now opens the list); new checks for the row.
8. Fork glue: `keys_double` in `pmr171_keys_glue.c` with `Pmr171UiKeys_DoubleCodes` (none in channel mode, UHSDR's menu, apps, the FT8/text screens); the queue carries kind 2; `Pmr171UiKeys_OpenModes` for SET. Uncompiled (no ARM build in this job).

## Not done (out of calls)
- Mockup "Modes" view, the panelsim scene, `mockup-shot.js` and `compare.py` pictures (item 1's mockup part and item 5): none made, so nothing compared.
- Link id 553 (item 4): not verified. UHSDR's `ConfigEntryInfo` has the id like the others; the link's `OP_SET_VALUE` handler (`pmr171_oproto_glue.c` line 777) was not read.
- In FT8, JS8 and the text screens MODE stays immediate (no double there).

## Checks
Host on 30fd47d: test_keys ok, test_uikeys 7142 checks 0 failed, test_uiapps 896 checks 0 failed. Full `make -C firmware check test`: ran to the end on 30fd47d, 0 FAIL or error lines, last line: test_aprs_glue: 4 checks, 0 failed

## Device check for the owner
1. MODE short from LSB: USB after about 0.3 s, then CW, AM, FM, RTTY, PSK31, FT8 (FT8 screen), JS8, LSB.
2. MODE twice quickly: the "Modes" list, no step. Knob moves; MODE ticks; knob press picks that mode and closes.
3. Hold MODE in USB flips to LSB; in FT8 shows the message and stays.
4. SET > MODE key: knob press opens the same list; right steps the presets; power cycle keeps it.

## Next
Mockup "Modes" view (P171 Mono, the mockup's colours and key line), panelsim scene, `mockup-shot.js` and `compare.py`; read `OP_SET_VALUE` for id 553; the coordinator's ARM build of fork 867c3380.

## Part 3 (job mode-key-3, budget 26)
Fork 61ead7af, main a98e844.
9. Link (item 3): `OP_SET_GET`, `OP_SET_STEP` and `OP_SET_VALUE` (`pmr171_oproto_glue.c` 765-781) find a UHSDR menu item by its menu number, not a store id, and the press list (store id 553) had no menu item: the link could neither read nor set it. Fork 61ead7af adds `CONFIG_PMR171_MODE_KEYS` ("MODE Key List", Configuration menu, last in the menu enum so no other number moves): 1 to 0x1FF, default 0x1FF, shown in hex. It writes `pmr171_mode_keys`, which the next MODE press and the list read; the store keeps it through the existing ConfigEntry (min 1, max 0x1FF). `mw_check_value` refuses 0 and anything above 0x1FF from the probed range. The link addresses it by the menu number `CONFIG_PMR171_MODE_KEYS`, not 553. A set goes in encoder steps (0x1FF to 0x001 is 510 steps over several passes). Uncompiled (no ARM build). No host test: the item is UHSDR menu code built only for ARM; test_menuwalk covers range refusal for every item.
10. Mockup (item 1, a98e844): a "Modes" popup drawn as the radio's `draw_list` and `mode_row`: amber frame, "Modes" and "MODE ticks", 13 px rows of name and "on MODE" or "off", "  now" on the mode in use; key line knob move, MODE tick, MENU pick. MODE twice within 300 ms opens it; a single MODE steps after 300 ms, to the next ticked mode. Knob and arrows move, MODE ticks, MENU or the knob press picks and closes, held closes, other keys close and act. Not compared with `docs/screen-plan.md` (out of calls). The mockup keeps the last ticked mode on; whether the radio's tick (`uikeys.c` line 284) does too was not read.
11. Pictures (item 2): not done (out of calls). panelsim `check.py` on a98e844: 2/18 scenes pass, because panelsim's main build does not link since mode-key-2; the coordinator's master fix ("panelsim: link the mode key glue") was not on origin/master when checked, so not merged.

### Checks (part 3)
Full `make -C firmware check test` on a98e844: ran to the end (checked by the coordinator 01:03 UTC), no failure lines, last line "test_aprs_glue: 4 checks, 0 failed".

### Next (part 3)
Merge master's panelsim fix and rerun `check.py`; the panelsim scene with one mode unticked, `mockup-shot.js` view and `compare.py` entry; read `uikeys.c` 284 for the last-mode rule; compare with the screen plan; the coordinator's ARM build of fork 61ead7af. Device: set "MODE Key List" to 003 over the link, MODE steps LSB and USB only; 0 and 200 refused.
