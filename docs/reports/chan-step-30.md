# chan-step-30: a channel saved at step 26-30 (release audit item 40)

Branch `chan-step-30`, from #214's head 6b2521f66; draft pull request on master, sits on #214.

## Result
Item 40 is closed by #214: its current head already recalls these channels as the audit asks. No firmware change.

- Storage (`firmware/chanui/chanui.c`): byte 5 keeps 26-30 as saved, whatever the programmer's tops; already covered in `test_chanui` (the steps-30-fix M2 loop).
- Recall (`pmr171_chanui_glue.c`, `recall_body`): sets level 30 - step for any stored 1-30, with no clamp of its own; `radio_management.c` does the rest.
- A 2 outside FM: 26, 28 and 30 come back at that step (step set, step in effect, step shown).
- A 0, A 1, A 3: the stored step is kept as set, the drive is held at 25, and the main view shows step 25 with "H". The code gives no screen note for it (none in `recall_body` or `RadioManagement_PowerStepShown`), and 25 is not drawn red there (red is above the board's stock top, 25).
- A channel saved before #214 (steps 1, 10, 25) comes back at its own step on A 0-3; A 2 never raises it.

## Test
`firmware/test/test_rmsteps_glue.c`: a new block runs the recall's level set over the real eepromcal and txprotect rules for the cases above. It passed on the first run, on #214's head with the test added (no fix needed, so no failing run before a fix).

## Gaps
- The test copies the glue's level set (30 - step) rather than extracting `recall_body` from the source; a later change to that line would not fail it.
- In FM a stored 26-30 recalls at 25 on A 2 too (FM's top is the stock's 25); already covered by the FM block in the same test.
