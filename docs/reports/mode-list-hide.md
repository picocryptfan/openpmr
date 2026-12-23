# mode-list-hide (22 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/mode-list-hide.md`. Branch `mode-list-hide`, from origin/master 31aa94b3b.

## Done
- f1ccfd10d: the Modes list (`uk_modes_open`, `modes_key`) shows only the modes not hidden by AM, CW and Digital on Mode (`ts.demod_mode_disable`, set into `uk_state_t.mode_hide` by the glue before each press, through `uk_mode_hidden`). The list shown is `md[]`/`nm`, as the band list's `band[]`/`nb`; the glue draws `st.nm` rows from `st.md`. The mode in use stays in the list on its own row even when hidden. CAT, the link and the app are unchanged (any mode).
- The rows' text ("the Mode key skips ..."), the manual's chapter 4 table ("off means the MODE key skips that mode") and UHSDR's rows all say the same; nothing in chapter 3 says the list shows every mode.

## Choices made (for the owner to check)
- Digital on Mode hides DIGI, RTTY, PSK31 and FreeDV: the modes the Mode key sets as UHSDR's DEMOD_DIGI (`pmr171_modekey_glue.c`), the modes that bit hides in UHSDR. FT8, JS8, WSPR and the other decoders run on USB and stay.
- FM on Mode and SAM on Mode not applied: FM on Mode is off by default, so following it would drop FM from the list on every radio; SAM is not in the list. Their row text says the Mode key skips them, which is now true only of UHSDR's own mode stepping. The owner's call.

## Tests (on f1ccfd10d, host only)
- test_uikeys 11908 checks, 0 failed: new `test_mode_list_hide` (all 8 combinations of the three rows from USB, the knob never landing on a hidden mode; the review's case from FM; CW and RTTY in use while hidden; all rows on gives the whole list). It uses the new API, so it can't build on master.
- test_uimodes 511, test_settings 6433457, test_uiapps 67762: 0 failed. test_fmapp, test_keyerapp, test_keyscreen, test_modekey_glue, test_modeset_glue, test_musicapp, test_txc_glue: ok.
- Firmware build: queued as `fw mode-list-hide test_uikeys test_uimodes`; not run by this job. Panelsim not run (a merge check was running).

## Conflicts
- #325 (mode-hidden-cat) doesn't touch the list. No open pull request changes the list's lines; #327 (ssb-band-side) and #239 (sideband-auto) change `pmr171_uikeys_glue.c` elsewhere.

## Device steps (not run)
1. CW on Mode and Digital on Mode off, AM on Mode off (default), on FM: MODE, then UP: USB; DOWN from FM: FT8. CW, AM, DIGI, RTTY, PSK31, FreeDV absent.
2. CW in use with CW on Mode off: MODE shows CW with "now"; the knob passes it once left.
3. CAT 0x0A CW with CW hidden still sets CW (#325's check, unchanged).

## Next
- The coordinator's build queue runs the firmware build; then the radio check above.

## panelsim-338-339 (22 Dec 2026)
- `fca00ff77`: panelsim scene `modeshide`: CW and Digital on Mode off, then MODE on USB. The sim reads the texts printed after the press: no row of CW, DIGI, FreeDV, RTTY or PSK31, and USB, FM and FT8 drawn, else it exits with the fault.
- panelsim not run on this branch: the job's calls went to #338's run and its fix, and a firmware build from the build queue started during the job. The scene is not compiled yet: whether it builds and passes is not known.
- Next: once no merge check or firmware build runs, `cd ~/Work/pmr171-wt/mode-list-hide && ~/Work/.venv/bin/python -I tools/panelsim/check.py`.
