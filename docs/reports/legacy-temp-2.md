# legacy-temp-2: legacy-temp-review's three low findings

1. Failed-NTC hold: report and comment now say 6 s (or to a key). A failed start-up row calls `Pmr171Lights_StartupFailed()` (lights glue) before the hold: fan rule set up, failed-sensor input latched, PG12 driven at once. Fork (pending), main docs (pending). Test: not reached by the host model (panelsim builds `ui_driver.c` without `PMR171_CAT`, so the call is compiled out there, and its stub row is always "ok", stubs.c:227); none added.
2. Stall test in `test_tick`: a tick 500 ms after the last read reads once, then none for 70 ms. Main (pending).
3. I2C1 branch of `HAL_I2C_MspInit` under `#ifndef PMR171_BOARD`. Pin check: `I2C1` added to `FULL_NO_CLOCKS`. Fork, main (pending).

Next: run test_meters (and its mutant), test_lights, pin check on the old ELF, then both builds.
