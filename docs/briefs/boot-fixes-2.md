# boot-fixes-2: the boot-review's fixes before release (the watchdog after a fault, and SWD writes)

Agent: pmr171-dev, Opus high (fault code that runs on the radio, and the runner's write rows). Call budget 40, hard: about 6 for reading, 18 for code and tests, 7 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 07:01 UTC by the coordinator. Building lane, both repositories. No config ids.

## Why

`docs/reports/boot-review.md` found no blocker in `boot-fixes`, but the refresh after a fault depends on two things no row has checked (the "WDG1" mark surviving the stock bootloader, `LSIRDY` reading 1), and a write row after a fault runs openocd's flash loader while the IWDG counts. If the refresh misses, the radio restarts every 32 s until powered off; a restore must still always be possible, even with our image faulting at every boot.

## Read only

- `docs/reports/boot-review.md` (38 lines), `docs/reports/boot-fixes.md` § Items 1 and 3.
- The fork: `drivers/pmr171/pmr171_fault.[ch]` (`Pmr171Fault_WdgBoot`, `Pmr171Fault_WdgKick`, `Pmr171Fault_Reset`). Here: `tools/swd/run.py` (the write rows, `dtcm-reset`, `iwdg-reset`, `heartbeat`; search), `tools/swd/test_run.py`, `docs/device-runs.md` lines 50-55, 78-82, 125-142, `docs/reports/rx-boot.md` lines 18-24.

## What to do

1. **Refresh without the two conditions:** the boot and every stage and main-loop pass write the IWDG refresh key whether or not the mark is there (it does nothing while the IWDG is stopped; say so with the reference you rely on). Keep the stretch only for when the mark is set, and never write the start key outside `Pmr171Fault_Reset`. Drop the `LSIRDY` condition. Host tests: no mark (refresh only, no other IWDG write), mark (refresh and stretch), and that no path writes the start key.
2. **Write rows after a fault:** every write row (`restore-store`, `restore-app`, `flash-boot-test`, and any other `--write`) reads the heartbeat and fault record first and saves them in the run's record (the loader's work area at `0x20000000` overwrites them), writes the IWDG refresh key (`IWDG1` `KR`, a register write, never flash) just before each program step, and never refuses a restore. When the mark reads "WDG1", the row says so and ends by telling the operator to power the radio off and on, since a restored stock app may not refresh our IWDG. Tests on the stand-in: the order of reads, refresh and program; the message.
3. **The two device facts:** `dtcm-reset` also reads `0x2001FF0C`; `iwdg-reset` reads `RCC_CSR` (`0x58024474`) after pass 2's start. Tests on the stand-in.
4. **Docs:** fix the out-of-date lines the review lists (`rx-boot.md:20`, `:23`; `device-runs.md:52`, `:80`, `:81`, `:140`), and add to `device-runs.md`: after a fault, power the radio off before the stock bootloader's update mode or the boot test image (both are reset within about 32 s otherwise).
5. **Report** `docs/reports/boot-fixes-2.md`, at most 40 lines: each item with its tests and commits, the warnings, what's untested until a device run, Next.

## Leave alone

- No device calls: no `openocd`, no runner commands against the probe.
- No change to the TX check, the TX refusal of `-DPMR171_RX_ONLY`, or which sectors a write row touches.
- `bt-link` is running in the fork's Bluetooth, menu and protocol glue: keep out of those files.

## Checks

On the final commits:
- `make -C firmware check test`; `~/Work/.venv/bin/python -m pytest -q tools/swd`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay 37, or the report names each new one.

## Done when

Branch `boot-fixes-2` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/boot-fixes-2` from local `master` (`94bdc50` or later), the fork's at `~/Work/pmr171-wt/boot-fixes-2/uhsdr` from local `pmr171` (`a33b0fde` or later). Hand back at most 10 lines.
