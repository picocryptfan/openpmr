# steps-usb: power steps 26-30 set over USB read back 25

Branch `steps-30` (draft #214). Brief `steps-usb` (21 Dec 2026). No radio, no firmware build (the coordinator builds after this).

## The path R4 used

The USB row R4 (radio-rx-3, 21 Dec 2026 about 18:16 UTC) set steps 1-30 with the link's STATE_SET, bit 5 (`OPROTO_SET_STEP`, one byte), read STATE's step back and the probe's `30 - power_level`; then CAT 0x28 d0 0-100 by 4, checked against `cat_power_step` (R4's CSV: path `link` for the 30 steps, `cat` for the d0 points). No settings write. Steps 1-25 and every CAT point passed; 26-30 read back 25 in STATE and by the probe.

## The clamp

`uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.c:420` (set_state) on `steps-30` before `38db6c9e`, and so on sitting-22dec, which merged #214:

    (void)RadioManagement_SetPowerStep(v->power_step > OPROTO_CHAN_STEP_MAX ? (uint8_t)OPROTO_CHAN_STEP_MAX : v->power_step);

`OPROTO_CHAN_STEP_MAX` is 25 (`firmware/oproto/oproto.h:170`, the channel tag's range). Added by `2ac51342` on this branch: the steps-30 job chose to keep the link at 1-25 because the app drew no red. A leftover, not a protection: the setter it calls already holds a step to the model's own `1-PMR171_POWER_STEPS` (`radio_management.c:376`), and the SWR trip, watt protection, PA temperature, TX timer, TX lock and TX range read no step (steps-30 report, `test_step30`). The owner's rule for 26-30 is the red number, which the app now draws too.

## Fix (`38db6c9e`)

- Link: STATE_SET passes the step to `RadioManagement_SetPowerStep`, which holds it to 1-30 on the PMR-171 (another model's top is its own `PMR171_POWER_STEPS`).
- App (`web/`): `oproto.js` gains `POWER_STEP_MAX` 30, `POWER_STEP_STOCK` 25 and `powerStepRed`; `app.js`'s power field takes 1-30 (label "Power step, 1-30") and draws the value in the TX colour (`--tx`) above 25.
- Not changed, with the reason:
  - CAT 0x28 (`cat_power_step`, `firmware/cat/cat_dispatch.c:499`) stays 1-25: it is the stock's 0-100 drive scale, whose 100 is the stock's top (step 25). Mapping 100 to 30 would put any stock app at full scale into the red steps with no warning. A CAT app can't ask for "step 28"; R4's CAT points all passed.
  - Hamlib: the PMR-171 driver (model 40001 in the installed Hamlib) lists no settable levels (`rigctl -m 40001 -u`: "Set level:" empty, "Can set Level: N"), so it sets no power.
  - Settings table: Tune power is already 1-30 (settings.c:188); "Point step" (the watts table) stays 1-25 by the steps-30 design (its points end at the stock's top).
  - Channels: the channel tag 0x0D stays 1-25 (`OPROTO_CHAN_STEP_MAX`, `chanui`), as steps-30 chose. A channel can't hold 26-30; that is a separate choice, not this bug.
- Runner: no change. R4 reads the top from the ELF (30) and expects it; with the fix the image should meet it (not run: no radio in this job).

## Tests (on `38db6c9e`)

- `test_setstate_glue`: new loop, STATE_SET step 1-30 reaches the setter as sent. Before the fix: 5 failed checks (26-30 passed as 25). After: ok.
- `web/test/power-step.test.js`: new test, `POWER_STEP_MAX` 30, red above 25, STATE_SET step 28 encodes and decodes. Before: 1 failed (2 passed). After: 3 passed, 0 failed.
- Also run after: `chan-steps.test.js` 4 passed, `channels.test.js` 7 passed, `node --check web/app.js` ok. No full suite (merge-check queue), no firmware build.

## Docs

`docs/protocol.md` STATE and STATE_SET: the step is 1-30 on the PMR-171 (1-25 on builds before steps-30). `docs/reports/steps-30.md`'s line on the link now points here. Docs that still say 1-25 for the VFO step: those listed in the steps-30 report's last section (`docs/manual/03-keys-and-screens.md`, `docs/manual/04-settings.md`, `docs/settings-app.md`), not changed here.

## Next

The coordinator builds `steps-30`, then the USB row R4 runs again on an image with `38db6c9e`; steps 26-30 should read back as set.
