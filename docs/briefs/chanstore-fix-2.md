# chanstore-fix-2: the host flash test and the fault path's noreturn, found by the merge check

Agent: pmr171-dev, Opus high. Call budget 25, hard. Building lane. Written 30 Nov 2026 01:12 UTC by the coordinator. Same branch `chanstore-fix` in both repositories, worktree `~/Work/pmr171-wt/chanstore-fix` (the fork at its `uhsdr/`). Base: master `dd62dd8`, fork `0b467472`.

## Why

The coordinator's merge check on the merge (master `09121de`, fork `eac281ac`) failed `make -C firmware check test` with exit 2: the host build of the flash store test compiles the fork's `uhsdr_flash.c`, which now uses H7 flash registers and core intrinsics the host stub lacks. firmware-pmr171 and negtest also went from 37 warnings to 38. The report's test line named master commits, not the fork commit the host test compiled.

## Do

1. The host flash test. Errors in `uhsdr_flash.c` at lines 127, 131-132, 313-319 and 328: `stub_flash_regs_t` has no `SR2` or `CCR2`; `FLASH_SR_SNECCERR`, `FLASH_SR_DBECCERR` and the `FLASH_CCR_CLR_*` flags are undeclared; so are `__disable_fault_irq`, `SCB` and its masks, `__DSB` and `__ISB`; one integer-to-pointer cast. Extend the host stub so the target code builds unchanged; add a host guard in `uhsdr_flash.c` only where that can't work, and say why. Add host cases for the probe: a double-ECC flag on a read, and a single-ECC flag cleared and counted.
2. `drivers/pmr171/pmr171_fault.c:58: 'noreturn' function does return`: make the path provably not return (after the reset request, a loop the compiler can see), and bring firmware-pmr171 and negtest back to 37 warnings.
3. Checks on the final commits of both repositories, naming both: `make -C firmware check test` (the flash store cases all pass), pytest and node; in the fork, firmware-pmr171 and negtest through `tools/build-uhsdr.sh`, warnings counted against 37.
4. Report: a "Fix 2" section at the end of `docs/reports/chanstore-fix.md`, and correct its Checks line (which fork commit the master tests compiled).
