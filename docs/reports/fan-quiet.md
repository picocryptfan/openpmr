# fan-quiet: no fan noise at start-up, the PA still cooled

Job fan-quiet-1, 5 Dec 2026. Branch `fan-quiet`: main c392c1c9, fork 0b84e395.

- **Cause (from the code)**: `pmr171_lights_glue.c` set PG12 up only on the first pass of `Pmr171Lights_Poll` (main loop, `CatDriver_HandleProtocol`) and ran the rule at once with no PA temperature, which `lights_fan_step` reads as unknown: full. The first temperature came with the first battery average, 32 ADC1 reads (`METERS_BAT_SAMPLES`) one per `SCTimer_VOLTAGE` expiry (8 x 10 ms ticks), so at least 2.56 s, then up to 1 s to the next fan step: full for about 2.6-3.6 s from the main loop's start, longer if the UI state machine reaches the power-supply state less often than every 80 ms (a guess, not timed). A reading of 44 (FAN-EN-TEMP 45, inside the 1-degree hysteresis) kept it on after that.
- **Before the main loop (guess)**: our `MX_SPI6_Init` skips PG12 on the PMR-171, so it stays in its reset state (high impedance) through the whole boot (splash, set-up). Whether the fan's driver turns on with the pin floating is not known from the docs; it would add the boot time to the noise. The stock bootloader's handover was not read.
- **Stock**: the docs say only that the stock sets PG12 up as a push-pull output its fan routine writes (`docs/pin-map.md` PG12, `docs/hardware-reference.md` line 159); nothing on its start-up level. The stock routine in the flash dump was not read (budget).
- **Fix**: `Pmr171Lights_Early` drives PG12 low right after `MX_GPIO_Init` in `main.c`. A new start-up state, `LIGHTS_TEMP_PENDING`, keeps the fan off until the first reading; `lights_fan_temp` picks the rule's input. The meters give the first temperature after 4 reads (`METERS_TEMP_FIRST`, about 0.32 s), then every 32 as before; the battery result still waits for 32. The setting ids 498 and 499 and their defaults (45, on) are unchanged.
- **PA cooling**: in TX before a reading the fan runs full; after a reading, in TX or not, the rule as before. A failed sensor (a conversion out of range: open or shorted NTC, `meters_temp_failed`, told apart from none yet) runs it full, as does no reading within `LIGHTS_FAN_WAIT_MS` (10 s) of the first pass.
- **Tests**: `firmware/test/test_lights.c` (off before the first reading, the rule after, full on a failed sensor, full past the wait, full in TX before a reading and the rule after) and `test_meters.c` (first temperature at 4 reads, a shorted NTC failed, none yet not failed).
- **Checks**: CHECKS
- **Device check (coordinator)**: power on and listen: no fan from power-on through the boot; read `fan_level` (0xFF off) and `meters.temp_c` over SWD about 2 s in.

Next: NEXT
