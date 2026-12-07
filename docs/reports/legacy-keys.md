# legacy-keys: one key map, through uikeys (purge job 2)

Main `legacy-keys` 2a03ea33, fork `legacy-keys` bdfeb7de (base: main 197dfc4b, fork c7bbc856). Plan `docs/legacy-purge-plan.md` K1, K3, K5.

- Out of the PMR-171 build (fork bdfeb7de, `#if !defined(PMR171_BOARD) // legacy-keys`): `key_sets` and its three tables, `UiDriver_HandleKeyboard`, `UiDriver_ProcessKeyActions`, the old click state machine in `UiDriver_KeyboardProcessOldClicks` (it keeps `Keypad_Scan` and our poll), 30 `UiAction_*` our rows don't call (the TX ones too: `ToggleTxRx`, `ToggleTuneMode`, `ToggleTxDisable`, `PowerHold`), encoders 1-3 (`CheckEncoderOne/Two/Three`, `ChangeEncoder*Mode`, `IsApplicableEncoder*Mode`), `KeyTestScreen`, `WaitForBandMAndBandPorPWR`; `km_buttons` and UHSDR's button mask (`uk_uhsdr_mask`, `UK_R_UHSDR`) are gone: UHSDR's raw key reads see no key. All 48 names are on `tools/legacy-symbols.txt`. Size: see Checks.
- MENU against the knob: they can be told apart. The knob press is its own pin, PG9; MENU is the matrix pair PE4-PB4 (`docs/hardware-reference.md`, read 30 Nov: a tap took PG9 low, a MENU hold set bit 10 with no PG9 change). The stock gives both code 10; ours gives PG9 `KEY_KNOB` (31), so MENU reaches `[UK_MENU]`.
- Keys whose action changes (sheet `docs/button-test-2026-12-07.md`): MENU short on the main screen does nothing (was a tuning step; row 20 expected this); MENU short in UHSDR's Settings closes it (was value +1; row 78 says back one level); on the text/FT8 screen MENU short is the send line's message, the knob press the mark (`uimodes`, untouched); the mic's P2 and a link's MENU act as MENU, not the knob. Knob press: unchanged everywhere. Channel mode: MODE, MODE held, BW keep UHSDR's jobs (next mode, other sideband, next filter) through a new channel map (`uk_map(UK_SCR_CHAN)`, `UK_R_CHAN_MAP`); BW held keeps the FM tone burst. Lists, panels, apps: MENU and the knob press were already the same action.
- Tests: `test_uikeys` gains `test_every_key` (every key and hold of `map_main` reached from a code and routed to our map, every code on every screen routed to one of ours, MENU and the knob apart, channel MODE and BW); it would fail on the base (code 10 gave `UK_ENC`, `UK_R_UHSDR` existed). Changed to the new spec: `test_uikeys` mic P2 is MENU, MENU in Settings closes, channel MODE routes to our map; `test_keys` PG9 is `KEY_KNOB`. Panelsim key scenes: not added (see Next).
- Checks: running (see Next).

## What to check on the radio (no TX)
1. The button-test sheet, every key and hold; MENU short does nothing on the main screen, the knob press steps.
2. MENU and the knob press each close a list or panel; MENU held and the knob held open the apps.
3. Channel mode: MODE, MODE held, BW, BW held; the knob press and MENU as before there.
4. `key-code`: the knob press now shows 31, MENU 10.

## Next
Waiting on the detached checks (`$CLAUDE_JOB_DIR/tmp/lk-run/run.log`): build, `make check test`, panelsim; then fill Checks, bank 1, ELF.
