# ui-panels report

Main `ui-panels`, fork `ui-panels`. Brief `docs/briefs/ui-panels.md` (with item 1a, merged from master b9e656d in `241e0ec`, no conflicts).

## 1. Panels (main 9713e91, fork 1d4cd0cc)
- `firmware/uikeys`: the mockup's POP as `uk_panel()`: AF (Audio), RF (RF and IF), BW held (Spectrum), DSP, PA (Power), BAND held (CW keyer), SPLIT held (CTCSS), RF held (USB audio), R/X held (Repeater offset). `uk_press` runs the mockup's popKey: the knob and ◀ ▶ change the row's value, ▲ ▼ pick a row, MENU, the knob press or the panel's own key short close it, any other key closes it and does its own job (another panel key opens that panel). SPLIT short still has no panel (the split screen).
- Rows bound to `firmware/rxpanel` and `cwpanel` take their ranges, steps and the stock's names; the fork reads and sets them through the CAT glue's own path (`Pmr171Cat_RxGet/RxSet/CwGet/CwSet`, new, wrapping `glue_rx_ctl` and `glue_cw_ctl`), so a panel change and a CAT change act the same. Bound: Volume, Treble, Bass; RF gain, AGC, IF gain, Squelch, A/B; NR strength, NB threshold; CW speed, keyer, pitch.
- Stored only, drawn with a trailing ` *`, and a change shows "* Stored only: nothing uses it in this image yet" on the key line: Speaker, Line out, Attenuator, the whole Spectrum panel (left to `rx-sound`, which owns the spectrum), Auto notch, AFC, all of Power (no TX call is reached), Break-in, CTCSS, USB audio, Repeater offset.
- Fork: each panel is drawn as drawPop (`pop_frame`, `pop_row`, shared with the band list); a row move redraws the two rows, a value change redraws its row, each drawn over in place with no clear first. While a panel is open the knob never tunes, and the spectrum waits (`Covers`).
- Host test `test_uikeys` `test_panels`: each panel's rows, keys, defaults, every value's text; each bound row's step from every value equal to `rxp_step`/`cwp_step`, its ends equal to `rxp_clamp`/`cwp_clamp`, its text equal to `rxp_show`; opening and the closing rules for every panel; PA's L range keeping the power at 5 W. Passed on its first run.

## 1a. UHSDR's menu (main 6bf848d, fork 8e75ed5a)
While UHSDR's menu has the keys, `uk_route` gives them to us and `uk_uhsdr_mask` gives UHSDR's buttons nothing; `uk_menu_key` maps them, and the glue calls UHSDR's own menu functions:
- knob turn, ▲ ▼: `UiMenu_RenderChangeItem` (encoder 2's job: rows; ▲ is up).
- ◀ ▶: `UiMenu_RenderChangeItemValue` (encoder 3's job: the value; on a group it opens or closes it).
- knob press short (code 10): as ▶, so it opens a group. Code 10 is shared by MENU and the knob press (`keys_map.c`), so MENU short can't close the menu as well; code 10 held closes it (`UiAction_ToggleMenuMode`, F1's job), as it opened it.
- No key reaches F2-F5 (previous/next screen, default): the rows run on across screens.
- Host test `test_route`: in UHSDR's state every mapped code goes to us and none to a raw button; each key's menu job. Its first run had 4 failures from the test's own call-order bug (an argument read before `uk_key_of_code` set it); fixed in the test, then 0 failed.

## Differences from the mockup (no pictures yet)
Bound rows show the radio's ranges and names: AGC I-V and OFF (mockup fast, medium, slow, off); RF gain 0-100 step 2 (0-50); IF gain 0-80 (0-50); Volume 0-30 (0-31); Treble and Bass -20 to 20 step 2 (-6 to 6); NR strength 1-200 step 5 (1-10); NB 0-15 (1-10); "Preamp A/B" A or B (Preamp off/on); keyer iambic, iambic reversed, straight (iambic B, iambic A, straight); speed 5-48 (5-50); pitch 400-2000 (300-1000). The ` *` marking is ours.

## Not done (out of calls)
Item 2 (TX triangle, background), item 3 (fill count scene), item 4 (pictures).

## Checks
`tools/job-checks.sh` on main 6bf848d, fork 8e75ed5a, done 15:31Z (`build/job-checks.txt`): `make -C firmware check test` rc 0 (`test_uikeys` 7062 checks, 0 failed); panelsim rc 0; SWD 173 passed; `firmware-pmr171` and `-rx` rc 0, 37 warnings each (baseline 37), no new warning; the EEPROM, pin and tool negative tests pass.

## Not checked on the radio
All of it. A UHSDR value outside the row's range (the AGC threshold UHSDR allows to 120) shows clamped and is set from there on the first change. RF gain with B selected: the row keeps A's 0-100 step 2; the CAT path clamps to 48.

## Next
1. Items 2, 3 and 4 in a follow-up job; then bind the Spectrum panel once `rx-sound` is merged. 2. Device plan in `docs/device-runs.md` § "Plan: the quick panels and UHSDR's menu".
