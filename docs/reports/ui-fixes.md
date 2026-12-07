# ui-fixes: Apps grid, battery by the clock, power key, seconds (7 Dec 2026)

Branches `ui-fixes`: main (base 559915a6), fork (base b1afa861).

- Power key: `uk_key_of_code` (`firmware/uikeys/uikeys.c:162`) had no case for code 16, so `[UK_PWR]` was never reached. Fix: code 16 maps to `UK_PWR`. `test_power_key` and the `test_codes` row (which asserted 16 unmapped) failed before (4 checks), pass after: short press gives `UK_A_METER` on main, with a panel up, in digit entry and asleep never `UK_A_POWER_OFF`; no double press on it. The hold's `UK_A_POWER_OFF` has no case in the fork glue (`pmr171_uikeys_glue.c` default: "Not in this image yet"), unchanged.

## Next
Apps grid, battery by the clock, seconds; then the build and checks.
