# store-15: the store's read-back hits a stale D-cache line

Main `store-15` (53e3798 test), fork `store-15` (d8f43279 fix). Based on master cced6e4 and fork d5bf217c.

## Cause: confirmed from the code and the ARMv7-M rules

- `pmr171_fw_read_n` (fork `uhsdr_flash.c`) makes every load of sectors 10-14 after `__disable_fault_irq()`: FAULTMASK raises the execution priority to -1. ARMv7-M MPU_CTRL.HFNMIENA: at priority -1 or -2 with HFNMIENA 0 the MPU is off for those accesses and the default memory map applies, where 0x00000000-0x1FFFFFFF is normal, write-through cacheable. The device read MPU_CTRL 0x5 (HFNMIENA 0) and CCR with the D-cache on (`main.c` `SCB_EnableDCache`). So each guarded load allocates its 32-byte line.
- `Flash_PageIsErased` (the scan before the marks are written) loads every line of the page as erased. The HAL's program writes run at thread priority, MPU on, region 2 not cacheable, so they don't touch the line; every read-back load (`pmr171_readback`, up to 0x40000) then hits it. The only invalidates were after the read-back (`Pmr171Flash_ChanProgram`) or after an erase, never between a load and a later program. That is image Y: step 10, sector 10 word 0, with SWD (which bypasses the core's cache) seeing the mark.
- All loads of sectors 10-14 go through `pmr171_fw_read_n`: the scan, the blank and erase checks, the read-back, the slot reads, `Pmr171Flash_ChanReadable` and `Pmr171Flash_Readable` (the channel store). The only other FAULTMASK load, `guarded_read` in `pmr171_fault.c`, reads 0x2001FF00 in DTCM, which the D-cache doesn't serve.

## Fix (fork d8f43279)

1. `pmr171_fw_read_n` invalidates the lines its loads cover (`SCB_InvalidateDCache_by_Addr`, `nfw` 32-byte flash words from a 32-byte aligned address) right before the loads and again right after, inside the FAULTMASK and BFHFNMIGN section. The CMSIS call has its own `__DSB`/`__ISB`. The lines are never dirty (write-through, nothing writes bank 2 through the cache), so the invalidate loses nothing.
2. The comments that said bank 2's loads can't be cached now say why they can.
3. Two existing invalidate casts gained `(uintptr_t)` so the host build compiles them (no change on ARM). The store's format, state words and guard bounds are unchanged.
4. HFNMIENA 1 (`MPU_HFNMI_PRIVDEF`) is not set: the invalidate is enough. It would make FAULTMASK loads use region 2 (not cacheable), but it would also put the HardFault and NMI handlers under the MPU, so a handler touching an address the regions forbid would fault at priority -1 and lock up the core.

## Tests

- `test_flash_store` gained a D-cache model (loads under the guard allocate lines; programs and erases don't update them; an invalidate drops them) and case "D-cache at FAULTMASK: a line loaded erased is not read after the program (image Y)". On the base code plus the model's hook: 5/32 passed; the new case failed at its first check (Flash_Init failed), as on the radio. With the fix: 32/32 passed.

- ARM build, `tools/build-uhsdr.sh firmware-pmr171` on main 53e3798 with fork d8f43279: rc=0, 152 s, 0 errors, 37 warnings (not checked for `uhsdr_flash.c`: the full log was not found); flash guard 59 checks, 0 failed; layout ok (4 sections in 0x08020000-0x0813ffff, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff); eeprom, pins and saicheck ok.
- `make -s -C firmware check test` on 0a23e97 with fork d8f43279: still running at hand-back: pid 35990 (detached group), log /home/user/.claude/jobs/8d7d82b5/tmp/s15-check.log; the coordinator reads its last line.

## Device run that proves it (coordinator)

1. Build the image from fork d8f43279 and flash it (needs the owner's OK).
2. Start A and start B: `diag` at 30 s or later shows Flash_Init 0 and no store failure.
3. Change the band, power off, power on: the band is kept.

## Next

- Coordinator: read the check's result, merge, then the device run above.
