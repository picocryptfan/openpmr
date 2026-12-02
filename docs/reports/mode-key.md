# mode-key report

Job mode-key, 2 Dec 2026. Branch `mode-key` in both repositories. Brief changed mid-job by the owner (via the coordinator): hold MODE stays the sideband flip, no CW-R entry, every mode on the press list by default, the tick view lives in SET.

## Done
1. The press (firmware 4506303, 61d497f; fork d04e609f): MODE steps LSB, USB, CW, AM, FM, RTTY, PSK31, FT8, JS8 (`uk_mode_next`), skipping modes off the press list, no back step. FT8 and JS8 set USB and id 523 (FT8 keeps FT4, JS8 its last submode, `uk_mode_523`); every other mode sets 523 off. RTTY and PSK31 set DIGI and the submode. The radio side is `pmr171_modekey_glue.c` (through `UiDriver_SetDemodMode`, so each mode keeps UHSDR's filter; refused while sending or tuning, as before). A change during an FT8 send stops it through the FT8 glue's existing `send_tick` check (`FXR_S_MODE`); I did not change the send code.
2. Hold MODE: the sideband flip as today; in FT8 and JS8 it changes nothing and shows "No other sideband in FT8 or JS8".
3. The setting: config id **553** (`EEPROM_PMR171_MODE_KEYS`, UInt16, a bit per `uk_mode`, default 0x1FF, all on; `EEPROM_FIRST_UNUSED` now 554). SET has a "MODE key" row: every mode, SSB/CW/AM/FM, SSB and data, or "your own list" (any other mask, kept as is).
4. The tick view (pure, tested): `UK_P_MODES`, opened by `uk_modes_open`; knob and arrows move, MODE ticks (the last mode on can't be ticked off), MENU or the knob press closes. Its radio drawing is in the uikeys glue's list code ("Modes", "MODE ticks"), but nothing on the radio opens it yet.

Full `make -C firmware check test` on 61d497f: still running at hand-back (pid 3637385, log ~/.claude/jobs/8d7d82b5/tmp/modekey-checks.log); 25 suites passed so far, no FAIL lines. Not a pass yet. Tests: test_uikeys 7136 checks, test_uiapps 891, test_uimodes 107, 0 failed (on 61d497f). `test_mode_key` covers the step with skips, 523 on and off, the hold in FT8/JS8, the tick, the default. The main-map test row for MODE is unchanged (hold = sideband).

## Not done (out of calls; budget 38)
- Mockup "Modes" view in `docs/screen-mockup.html`, SET opening the tick view on the radio, the panelsim scene, `mockup-shot.js` and `compare.py` pictures.
- Not checked: that the link's settings read and write id 553 like other config ids (I found no per-id table in the oproto or menu glue, so it is likely generic; unverified). `tools/check-boolorder.py` needs the image's make (coordinator's build).
- No ARM build: the fork glue is uncompiled. Watch `ts.digital_mode = dig` (type) and `RadioManagement_CalculateCWSidebandMode` no longer used.

## Device check for the owner
1. MODE short from LSB: USB, CW, AM, FM, RTTY, PSK31, FT8 (FT8 screen), JS8, LSB.
2. Hold MODE in USB flips to LSB; in FT8 shows the message and stays.
3. SET > MODE key > "SSB, CW, AM, FM": MODE skips the data modes; power cycle keeps it.

## Next
The owner's latest change (coordinator, after these commits) is not built yet: a double press of MODE opens the mode list (knob moves, knob press or MENU picks and closes, a key ticks; no CW-R), a single press acts only after a ~300 ms named window, hold stays the sideband flip. The same list opens from SET. Order: (1) mockup Modes view, then a pick in `modes_key` (MENU/knob press: a pick action, `UK_A_SET_MODE` was in the first firmware commit) and the radio's handling; (2) a double event in `firmware/keys` only for keys whose map has a double action, with host tests (single after the window, two presses give one double and no step, hold still long, the hand mic the same); (3) SET's row opening `uk_modes_open`; then panelsim scene and pictures, and check the link reads id 553.
