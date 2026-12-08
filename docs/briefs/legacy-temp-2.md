# legacy-temp-2: legacy-temp-review's three low findings

Agent: pmr171-dev, Opus high (start-up path and pins). Call budget 25, hard: 3 for reading, 14 for the fixes and tests, 8 for the builds and the report. Never guess (a hard rule since 8 Dec 2026). No device, no `openocd`, no USB serial port, no key-up.

Worktree `/home/user/Work/pmr171-wt/legacy-temp-2`, branch `legacy-temp-2` in both repositories (main 3841afd1, fork 2f551c29). Read `docs/reports/legacy-temp-review.md` (findings 1-3 with file:line) and `docs/reports/legacy-temp.md`.

1. The failed-NTC start-up hold: correct the "15 s" in `docs/reports/legacy-temp.md` and the stale comment at `ui_driver.c` about :6382 to the 6 s the code holds. Keep the hold (a failed sensor shown at start-up is useful), but make the fan's failed-sensor rule apply before the hold starts, so the fan doesn't wait 6 s; a host or panelsim check, failing before, if the host model reaches it; otherwise say so.
2. A test of "no catch-up burst after a stall" (`meters.c:172`): a tick after a long gap reads once, failing with `last_ms += METERS_READ_MS`.
3. The I2C1 branch of `HAL_I2C_MspInit` (`basesw/ovi40-h7/Src/i2c.c:171-187`, PB6/PB7 AF4) out of the PMR-171 build, since PB6/PB7 belong to the Bluetooth glue; the legacy check or the pin check fails if it comes back (a negative).

Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lt2-*`. Every run through `tools/capped.sh`. Checks: `tools/build-uhsdr.sh firmware-pmr171` and `tools/build-uhsdr.sh firmware-pmr171-rx` (rc 0, warnings at most 36 each, layout, legacy and pin checks ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/legacy-temp-2-<fork hash>.elf`, checked to exist), your new tests, `make -s -C firmware test` targets your change touches. The coordinator runs the whole panelsim and `make check test`. Commit and push after each step, in both repositories where both change. Report `docs/reports/legacy-temp-2.md`, at most 12 lines. Hand back at most 3 lines. Written 8 Dec 2026 by the coordinator.
