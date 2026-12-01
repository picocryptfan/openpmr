# rx-readback: the store's read-back fails after a program that landed

Agent: pmr171-dev, Opus high (code that programs and erases flash on the radio). Call budget 40, hard (room for the checks run): about 10 for reading, 16 for code and tests, 6 for the checks, the last 8 for the plan and the report. Items are in priority order. Written 1 Dec 2026 19:45 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master`, fork `pmr171` 3d8b92de. `rx-panel-dma` runs beside you on the panel driver: leave it alone.

## Why

Image K (fork 3d8b92de, rx-store's fixes in) on the radio since 19:35 UTC, sectors 10-13 restored blank from the backup just before. `diag` (`~/Work/pmr171-re/swd/runs/20261201T1936*-diag-image-k*.txt`, `...T1938*-diag-image-k-later.txt`):

- `pmr171_store_state` at 19:36: `00030001 0000ffff 00000008 00000000`: `Flash_Init` failed (1), step 8 (`PMR171_ST_READBACK`) at flash word 0 of sector 10, SR2 bits and HAL code both 0.
- At 19:38: word 2 now `00200108`: read back differs at flash word 8193 from sector 10, that is 0x08180020, sector 12 (the channel store's).
- Read-only SWD reads at about 19:40: sector 10's first flash word holds exactly the mark `Flash_InitA` writes (the same bytes image J left), the rest of sector 10 blank; sector 12 blank from its base through 0x08180060. FLASH CR2 `0x21` (locked), SR2 `0x00010000` (EOP only), CR1 `0x31`. SCB CCR `0x00070200`: the D-cache is on.

So `HAL_FLASH_Program` returned OK and the word landed (sector 10), yet `pmr171_fw_equals` said it differs; and something programmed or tried sector 12 at boot, which reads blank now. The comment above `pmr171_fw_read_n` says bank 2 is not cacheable (`MPU_Config`): not checked.

## Read only

`docs/reports/rx-store.md`, `docs/reports/store-review-2.md`. In the fork: `mchf-eclipse/misc/v_eprom/uhsdr_flash.c` (`Flash_Program`, `pmr171_fw_read_n`, `pmr171_fw_equals`, `pmr171_ecc_clear`, `pmr171_flash_done`, `Pmr171Flash_Chan*`), `basesw/ovi40-h7/Src/main.c` (`MPU_Config`, the caches), `drivers/pmr171/pmr171_chan_glue.c` (what it writes at boot, what it does when a program fails), `firmware/chanstore/`. `firmware/test/test_flash_store.c` and its stub.

## What to do

1. **The cause:** from the code, why the read-back of a landed word fails. Candidates, none checked: `pmr171_fw_read_n` returns unreadable (DBECCERR, or a bus fault status bit set by the program's posted writes or left by something else); the D-cache holding the blank line the blank check loaded (if `MPU_Config` doesn't cover bank 2 as the comment says); the compare's two buffers. Fix it, with a host test that fails before and passes after (the stub models whatever the cause needs: a cached line, a status bit).
2. **Evidence on the next failure:** a read-back failure keeps whether the read was unreadable (SR2's ECC bits, the bus fault status) or which word differed and the value read, in `pmr171_store_state`, decoded by `diag` (`tools/swd/run.py` `store_fail_line`; `diag-problems` changed `diag`'s end: touch only `store_fail_line`).
3. **Sector 12 at boot:** what the channel store wrote at 0x08180020 and why at boot (an import from the stock's channels?); what it does after a failed program (an erase? a retry each boot?), and that it can't loop or erase on every boot. Say whether sector 12 reads blank because the program never landed or because it was erased after.
4. **The next boot from today's state** (sector 10 holding only the mark, the rest blank, sector 12 blank): a host test that it ends with a valid page, at most one erase, and the channel store opened.
5. **Plan** in `docs/device-runs.md`: after the next flash (the owner's OK first), `diag` reads `Flash_Init` 0 and no failure; a setting changed, off and on, kept; the channel store's state.
6. **Report** `docs/reports/rx-readback.md`, at most 30 lines: the cause, each item with its commits and tests, the warnings, Next.

## Leave alone

No device calls. The panel and spectrum drivers, the band and key code. No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never the serial EEPROM, never flash sectors 0, 14 or 15; every erase and program through the existing guard. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!` (that pid lives for the whole run; never find it with pgrep), then wait on it in one call: `timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running. Builds queue behind `rx-panel-dma`'s: if still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, the layout, EEPROM, pin and bool-order checks pass, panelsim 9/9.

## Done when

Branch `rx-readback` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
