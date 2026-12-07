# smeter-fix: the old S-meter drawn over other screens, and the reading 15-20 dB high

Agent: pmr171-dev, Opus high. Call budget 50, hard: 8 for reading, 20 for the two fixes and their tests, 10 for the build and checks, 12 kept for the device runs (part 3, only on the coordinator's word) and the report. Written 7 Dec 2026 03:05 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Both are on the Monday 8 Dec repair list (`docs/test-pass-2026-12-06.md`, item 1), for a build people can use with TX on.

## Start

Worktree `/home/user/Work/pmr171-wt/smeter-fix`, branch `smeter-fix` (main 9803d236), and its fork worktree `uhsdr/`, branch `smeter-fix` (fork eae70011, test.6). Read by grepping and reading ranges only. Checks and build steps: `docs/working.md` (grep its headings first).

## Part 1: the old S-meter drawn over other screens (cause found)

The owner's photo, 7 Dec 2026 03:00 UTC: on Settings > Receive, a white double line with ten ticks is drawn across the AGC row. The owner: "S meter still appears randomly on some screens." That shape is the old UHSDR scale from `UiDriver_DrawSMeter` (`uhsdr/mchf-eclipse/drivers/ui/ui_driver.c:1972`), drawn at `ts.Layout->SM_IND`. `UiDriver_HandleSMeter` (4907) calls it when the ADC clips (Red, 4936) and when the clipping stops (White, 4945). It has no `PMR171_BOARD` guard, so it draws over whatever screen is up, each time a strong signal clips. Other meter paths already go through the main view (`UiDriver_UpdateTopMeterA`, `UiDriver_CreateMeters`, both `#ifdef PMR171_BOARD` into `drivers/pmr171/pmr171_mainview_glue.c`, which draws nothing while `hidden`).

1. Under `PMR171_BOARD`, nothing of the old meter is drawn. If a clip mark is worth keeping, it goes into the main view's own S-meter and follows `hidden` like `Pmr171MainView_SMeter`.
2. The same goes for `UiDriver_DeleteSMeterLabels` and `UiDriver_DrawSMeterLabels` at the RX/TX switch (about 3159 and 3198): they would show at Monday's first key-up. Check the TX meters (`UiDriver_HandleTXMeters`, power and SWR labels) the same way.
3. Grep `ui_driver.c` (and the other `drivers/ui/` files) for every other draw at an old layout field (`ts.Layout->SM_IND`, `PWR_IND`, and the rest of `ts.Layout->`) that the PMR-171 can reach without a guard or the main view. Guard each one that can be reached, and list them in the report.
4. A host test that fails before the fix, if the repository's panel simulator or host tests can show it (look for how the `settings-move` jobs ran `panelsim`). If none can, say so and why.

## Part 2: the reading is 15-20 dB high (cause not found)

The owner's photo of 2 Dec 2026, from the build of their Facebook post (`build/flash/rx-1c47bee7-mac7d65c-z.elf`, fork 1c47bee7, RX only), shows S6 at 7.108 MHz LSB with the antenna at night. On test.6 the radio's `sm` reads about -65 to -68 dBm (S9 and over) on 40 m, so the reading itself is high, not only the drawing. The clip mark showing up often suggests the ADC clips too.

1. `git -C uhsdr diff 1c47bee7 eae70011 --stat`, then only what bears on the reading: how `sm.dbm` is worked out (`RadioManagement_HandleIqGainAndSMeter`, 4863), any calibration offset (the serial EEPROM's, `docs/reports/calib-format.md`), the RF gain and auto RF gain, the preamp and attenuator defaults and their settings rows (the settings moves changed several), `ADC_CLIP_WARN_THRESHOLD` and `IQ_BIT_SHIFT` against this codec's sample width.
2. Fix the cause with a host test where one fits. If it's a default that changed, put back the old one and say which.
3. Don't flash the 1c47bee7 build to compare: its settings layout differs.

## Part 3: on the radio (only when the coordinator says the radio is free)

The owner is testing on the radio tonight. Until the coordinator's message says it's free, no `openocd` at all: finish parts 1 and 2, build with `tools/build-uhsdr.sh` (nothing else is building), run the checks, commit, push, write the report with Next and hand back. When told it's free: `python3 -I tools/swd/run.py flash-boot-test --write <ELF>`, `diag <ELF>`, `symbol --sym sm <ELF>` a few times on 7.108 MHz LSB with the antenna, `verify-protected`. Volume stays muted (`ts` word +8, low byte 0x00). Sectors 0, 14, 15 and the serial EEPROM are never written. No TX, no key-up. Leave the radio on your build and say so.

## Leave alone

`STATUS.md`, `docs/status-archive.md`, `README.md`, `web/`, `app/`, `tools/swd/` (use it, don't change it). Scratch goes under `$CLAUDE_JOB_DIR/tmp/sm-*`, never `/tmp`. Every test and runner goes through `tools/capped.sh`. Stop every run you start.

## Report

`docs/reports/smeter-fix.md`, at most 20 lines: each cause with its line, each fix, the tests and whether each failed before, the old draws found and guarded, the build and checks, the device readings if run, Next. Commit it alone, push both branches. Hand back at most 4 lines.
