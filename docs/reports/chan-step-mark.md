# chan-step-mark: the channel programmer shows the step in effect

22 Dec 2026, branch `chan-step-mark`, from `origin/chan-recall-2` at 990764e5 (#108's head, with #214, #260, #277, #98). Merges after #108.

## Why
With power steps to 30 on board A 2, FM on every board, and A 0/1 boards in every mode, transmit at step 25's power. The main view marks a kept step above that ("PA H 25 (28)"); the radio's channel programmer row showed the stored "step 28" with no mark, and the web app's CSV check said "1 to 25" while it accepts up to 30 (`~/.local/state/openpmr/reviews/steps30-chan-check.md`).

## Done
1. a66b3355e, firmware/chanui/chanui.c: one helper, `mode_top`, gives the top for a channel's mode from the tops the glue sets (`chanui_step_tops(Pmr171EepromCal_StepTop(0), Pmr171EepromCal_StepTop(1))`, that is `eepromcal_step_top`, the drive path's own). The edit path now uses it too, so there is no second constant. A stored step above the mode's top shows as "step 25 (28)"; a step at or under it shows as before.
   - Test first: `t_stepmark` in test_chanui. Before the fix, 3 of its 6 rows failed (FM at 28 on an A 2 board, USB at 28 on an A 0/1 board, FM at 30 on an A 0/1 board: each showed "step 28" or "step 30"). After the fix, all 6 pass.
2. 956a9c05d, web/channels.js and web/app.js: `parseCsv(text, info, state)` and `check(c, info, state)` take the app's radio state. The power step error gives "1 to N", where N is the board's top from STATE's `step_top`. With no top known, it gives "1 to 30 (FM transmits at step 25 at most)". The FM note also appears when the top is above FM's top. Accepting a step still goes up to 30 on every board: a channel kept at 28 on an A 0/1 board stays as the radio keeps it. The brief asked for the text only.
   - Test first: chan-steps.test.js "CSV ... 31 refused" now checks the text for no state, A 2 and A 0/1, and that 28 is kept on A 0/1. Before the change: 4 pass, 1 fail. After: 5 pass.

## Defaults chosen
- The mark's format is "step <top> (<stored>)", like the main view's "25 (28)". It is 12 characters in a 32-byte value buffer, and the menu line is "Menu Power    step 25 (28)" (26 of 40 characters).
- The web note's wording is "FM transmits at step 25 at most". The number comes from `O.stepStock(state)`, so it is 25 unless the radio sends another FM top.

## Tests (final code commit 956a9c05d)
- Host: test_chanui 0 failed, test_chanui_keyed 0 failed, test_chanrecall_glue ok, test_memmap ok. The full host suite was not run: it runs in the merge-check queue.
- Web (node --test): chan-steps 5/5, channels 7/7, oproto 22/22. `node --check web/app.js` ok.
- Firmware build: handed to the coordinator's build queue (`fw tune-keyed-band test_chanui test_chanui_keyed test_chanrecall_glue`) after this report's commit. Its result is not known here.

## Not covered
- On the radio, the programmer row has not been checked: no radio in this job.
- Not checked: how the web channel table's power picker shows a stored step above the board's top. The brief named only the range text.

## Next
Coordinator: read the queued firmware build's result, then merge after #108.
