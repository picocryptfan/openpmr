# ctl-vfo: VFO A/B, swap, copy, split, RIT and XIT from the app

Brief `~/.local/state/openpmr/briefs/ctl-vfo.md` (job 5b of the USB control plan; `docs/reports/app-gaps.md` A-7b, job 5). Branch `ctl-vfo` from master 642cfbdf. Code 06c1ef2d; docs in the commit after it.

## 1. How the radio does it today (file:line on 642cfbdf)
- A/B key: `firmware/uikeys/uikeys.c:24` maps `UK_AB` to `SWAP_AB` (press) and `COPY_AB` (hold). `pmr171_uikeys_glue.c:946-947` runs `UiDriver_Pmr171Action(P171_UA_SWAP / P171_UA_COPY)`, which is `UiAction_ToggleVfoAB` and `UiAction_CopyVfoAB` (`ui_driver.c:8790-8791`). The swap makes the other VFO the active one (`ui_driver.c:1389`, none in TX); A=B copies the active VFO's dial and mode into the other (`:1325`, refused while keyed by any route, `:1361`). The radio has no key that trades the two VFOs' contents, so "swap" here is the A/B key.
- SPLIT key: `pmr171_uikeys_glue.c:964-972`, `Pmr171Cat_SetSplit` (`pmr171_cat_glue.c:1137`), then `UiDriver_SetSplitMode` (none in TX, `ui_driver.c` after `:1420`).
- R/X key: `pmr171_uikeys_glue.c:956` (off, RIT, XIT); RIT into `ts.rit_value` (`:535`), XIT read at the key-up (`radio_management.c:1495`). CAT's setters `Pmr171UiKeys_SetRit` and `SetXit` (`:1098-1117`) take 20 Hz steps, +-1200 Hz (`uikeys.h:161-162`).
- The link before this: STATE already reported split (flags bit 1), VFO B (bit 2), RIT and XIT (vfo-keep, `pmr171_oproto_glue.c:315-330`). STATE_SET set the TX frequency only in split (`:410`) and had no VFO, split, RIT or XIT bit; KEY could press A/B, SPLIT and R/X, but RIT and XIT values only by R/X held and the knob. CAT: split, A/B, A=B, RIT and XIT (`pmr171_cat_glue.c:509`, `:579`, CAT 0x1B).

## 2. What changed (06c1ef2d)
- Protocol 1.8, after #241's 1.7: message VFO_CTL 0xA3 (client, control), u8 action and s16 value; cap bit 21 (#241 uses 0xA7 and bit 23, its own). Actions: 0 A/B, 1 VFO A, 2 VFO B, 3 A=B, 4 split off/on, 5 RIT Hz, 6 XIT Hz. Answered by STATE. A message, not STATE_SET bits: STATE_SET's u8 mask has two bits left and actions are not values.
- C codec `firmware/oproto` (`oproto_vfo_ctl_check`), Python `pmr171/pmr171/oproto.py`, JS `web/oproto.js`; shared vectors 2 good and 4 bad.
- Glue `pmr171_oproto_glue.c` `vfo_ctl`: calls the keys' own functions listed above; refuses every action with ERROR 7 while keyed or a key-up is asked (`opctl_may_retune`, as STATE_SET's frequencies). Split and XIT never skip a TX check: the key-up's check in `RadioManagement_SwitchTxRx` asks about the frequency it keys, the split VFO's plus XIT (`radio_management.c:1495`).
- App: `web/vfo.js` and the frequency sheet (`web/index.html` `#vfo-row`): A/B, A=B, Split, RIT and XIT, and a line saying which VFO, split and offsets; shown when the radio sets cap bit 21, live only with control. `web/link.js` `vfo()`.

## 3. Tests (on 06c1ef2d)
- `firmware` `build/test_oproto`: 0 failed, vectors 127 good, 156 bad; `t_vfo_ctl` new.
- `python3 -m pytest -q pmr171/tests/test_oproto.py`: 23 passed (`test_vfo_ctl` new).
- `node --test web/test/`: 335 passed, 1 failed: `channels` "reads all 1000 channels" (a 1.1 s timing test; this job changed nothing it loads); it passed on a rerun, 7 of 7. `web/test/vfo.test.js` new, 4 tests.
- Each new test fails without the change: they name 0xA3, cap bit 21 and 1.8, which master lacks. Version-naming tests moved to 8 (`test_oproto.c` t_update, `power-step.test.js`); JS vector counts 125 to 127, bad 148 to 152.
- `tools/layout-check.js` did not finish in 60 s here: not known whether it passes.
- Build `tools/build-uhsdr.sh firmware-pmr171`: see Build below.

## 4. Findings
- The link's pre-check before a key-up (`opctl.c:151`) asks the TX check about the split VFO's frequency but without XIT; the key-up's own check adds XIT, so nothing keys outside the TX range, but a refusal shows as the key-up's reason rather than the pre-check's. Not changed (outside the brief).
- Merging after #241: both set the version; whichever merges second keeps 1.8 and both rows.

## 5. Receive-only radio rows (the coordinator's)
1. HELLO, take control. VFO_CTL 2 (VFO B): STATE flags bit 2 set; the radio's screen shows VFO B. VFO_CTL 1: bit 2 clear.
2. VFO_CTL 3 (A=B), then VFO_CTL 0: STATE rx_hz unchanged, VFO B shown.
3. VFO_CTL 4 value 1: STATE flags bit 1 and tx_hz the other VFO's; the screen shows split. Value 0: bit 1 clear.
4. VFO_CTL 5 value 345: STATE rit_hz 340, the strip shows RIT +340, the receive pitch moves. Value 0: off.
5. VFO_CTL 6 value -200: STATE xit_hz -200, rx_hz unchanged. Value 0: off. No key-up.
6. Listen-only VFO_CTL: ERROR 4. VFO_CTL 7: ERROR 3.

## Build
Not run: a merge check was running (`pgrep -f` found it at 15:01 UTC) and the brief caps the wait past this job's budget, so the `firmware-pmr171` build, its text, data and bss, and so the glue's compile are the coordinator's. No build was left waiting on the lock.

## Next
Build `tools/build-uhsdr.sh firmware-pmr171` on this branch (the glue is not compiled yet); run the radio rows in §5.
