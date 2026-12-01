# rx-store: the flash store's first write fails on the radio

Agent: pmr171-dev, Opus high (code that erases and programs flash on the radio). Call budget 40, hard (room for the checks run): about 8 for reading, 20 for code and tests, 6 for the checks, the last 6 for the plan and the report. Items are in priority order. Written 1 Dec 2026 18:00 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` ff9ca9c, fork `pmr171` aad08d02. `rx-band` runs beside you on the band list and modes: leave those to it.

## Why

Image J (fork aad08d02) on the radio since 17:56 UTC. Its `diag` (17:56:47 and 17:57, `~/Work/pmr171-re/swd/runs/20261201T1756*-diag-image-j*.txt`): `store state 0x00030001 0x0000ffff`: `Flash_Init` returned 1 (HAL_ERROR); before the unlock both banks locked; bank 2 unlocked after; no saves. Sectors 10-13 were blank (0xFF) just before the boot (`verify-store` 17:56:16). A read-only dump about 2 minutes after the boot (`~/Work/pmr171-re/swd/runs/20261201T1759Z-sector10-image-j.bin`): sector 10 holds one 32-byte flash word at its base, `5031373173746f727265637601000000afcec8ce8c8b908d8d9a9c89feffffff` ("P171stor", "recv", 1, then its complement); the rest of sector 10 and all of sector 11 blank. So `Flash_InitA` took a path that programmed the first mark, then the next erase or program failed. A guess, unchecked: `HAL_FLASH_Lock` after that write relocks bank 2 and the next `HAL_FLASH_Unlock` leaves it locked (the same HAL V1.2.0 behaviour rx-keys fixed only at start-up).

## Read only

`docs/reports/rx-keys.md`, `docs/reports/store-review.md` (its two hardenings), `docs/reports/store-h7.md`. In the fork, `mchf-eclipse/misc/v_eprom/uhsdr_flash.c` (`Flash_Init`, `Flash_InitA`, `Flash_Format`, `Flash_Program`, `Flash_Check_And_EraseIfNeeded`, every lock and unlock), the HAL's `HAL_FLASH_Unlock`, `HAL_FLASH_Lock`, `HAL_FLASH_Program`, `HAL_FLASHEx_Erase` for bank 2. `firmware/test/test_flash_store.c` and its stub. `tools/swd/run.py`: where `diag` decodes `store state`.

## What to do

1. **The failing step:** from the code, which call follows the first mark on this path, and why it returns HAL_ERROR on bank 2. Fix it so every erase and program in bank 2 runs with bank 2 unlocked, and relock both banks after. Extend the stub so it models each bank's lock on its own, `HAL_FLASH_Lock` locking both, and the V1.2.0 unlock leaving bank 2 locked; a host test that fails before the fix and passes after, on this unit's start (sectors 10-11 blank).
2. **The next boot from today's state** (page 0 holding only the receive mark, page 1 blank): a host test that it ends with a valid page and erases at most once. No erase or format on every boot.
3. **store-review's hardenings:** skip `Flash_InitA` when bank 2 is still locked after the unlock; the stub's locked-bank erase as the real HAL does it, and a failed-unlock case.
4. **diag:** keep the failing step (which call) and the flash's error bits (`pFlash.ErrorCode` or bank 2's status register) in `pmr171_store_state`, decoded by `diag`, so one read names any later failure.
5. **Plan** in `docs/device-runs.md`: after the next flash (the owner's OK first), `diag` reads `store state` with Flash_Init 0 and no error; a setting changed, the radio off and on, `diag` before and after shows it kept and the save count risen. Note that `verify-store` will now see sectors 10-11 changed by our firmware: the flash chain restores them first with `restore-all`, so say whether `verify-store` needs a mode that names those two sectors as ours.
6. **Report** `docs/reports/rx-store.md`, at most 30 lines: the cause, each item with its commits and tests, the warnings, Next.

## Leave alone

No device calls. The band list and mode code (`rx-band`'s), the spectrum, panel and audio drivers. No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never the serial EEPROM, never flash sectors 0, 14 or 15, the channels' 12-13 untouched; every erase through the existing guard. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!` (that pid lives for the whole run; never find it with pgrep), then wait on it in one call: `timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running. Builds queue behind `rx-band`'s: if still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, the layout, EEPROM, pin and bool-order checks pass, panelsim 9/9.

## Done when

Branch `rx-store` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
