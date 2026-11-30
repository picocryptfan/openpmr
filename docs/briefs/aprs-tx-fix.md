# aprs-tx-fix: aprs-review's findings 1-4 on the aprs-tx branch

Agent: pmr171-dev, Opus high (a path that keys TX with no hand on the radio). Call budget 40, hard: about 5 for reading, 20 for code and tests, 7 for builds, the last 8 for the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 14:51 UTC by the coordinator. Building lane, both repositories, on the existing `aprs-tx` branches.

## Why

`aprs-review` (report on branch `aprs-review`: `git show origin/aprs-review:docs/reports/aprs-review.md`) found the beacon not ready to flash. Read its findings and the files and lines it names; nothing else is needed.

## What to do

0. In the main worktree, `git merge -q origin/master` first (stop-fixes touched `oproto.c` near TEXT_SEND; keep both sides).
1. **Finding 1 (blocks a flash):** refuse a send unless the TX audio runs through the FM branch (not DIGIQ, not any path that skips it such as `external_mute`), and end a send once the frame's bits at 1200 baud plus a margin (your choice, say why) have passed, whatever the audio path does. Host test or a pure helper test for the time bound.
2. **Finding 2:** `Pmr171Aprs_SendFrame` refuses without control on the port (`env_in_control`), so the held replay can't key.
3. **Finding 3:** a frequency change during a send ends it.
4. **Finding 4:** with `-DPMR171_RX_ONLY`, the APRS send code is not linked and its menu rows are hidden; show it with `nm` on the rx ELF (no `hdlc_tx_build`, `afsk_mod_*`, `Pmr171Aprs_SendFrame`).
5. If calls remain: findings 6 (a refused link send answers ERROR), 8 (changing APRS BEACON never beacons faster than the interval), and the new warning (firmware-pmr171 shows 38, baseline 37): fix it or name it.

## Leave alone

No device calls. `firmware/txpolicy/`, the protocol's message set, the web app, FT8's send code.

## Checks

On the final commits: `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`. Then `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, `firmware-pmr171-negtest`, one at a time, each after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Layout, EEPROM, pin and bool-order checks pass.

## Report

`docs/reports/aprs-tx-fix.md`, at most 30 lines: each finding with its fix, tests and commits, the warnings, what is still open. Push both `aprs-tx` branches. Hand back at most 8 lines.
