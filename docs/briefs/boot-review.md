# boot-review: is the normal image's fault, watchdog and flash code safe to flash

Agent: pmr171-dev, Opus xhigh (a review of fault, watchdog and flash code before the normal image is flashed). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 06:48 UTC by the coordinator. Read only, both repositories.

## Why

`boot-fixes` (`docs/reports/boot-fixes.md`) changed what runs when the radio faults: the fault path now starts the IWDG and the next boot refreshes it, an NMI resets the radio, three more handlers write the fault record, `Flash_Program` refuses with the banks swapped, and the boot has finer stages. If any of it is wrong, the radio could reset over and over, lose a restore halfway, or fault where nobody can tell why.

## Read

- `docs/reports/boot-fixes.md` (35 lines), `docs/reports/rx-review.md` (the findings it fixes), `docs/reports/rx-boot.md` § Stages and § Watchdog.
- The diffs: here `git diff 2d6fc45 19963b0`, in `uhsdr/` `git diff 453eb17f 554de18e`.
- Whatever code those reach: the linker script and startup file (where DTCM, the stack and the fault record sit), `tools/swd/run.py` (the write rows and `heartbeat`), the H743 reference manual if it is on this machine (never commit it).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree, after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`.

## Questions, each answered yes or no with the evidence

1. **Reset loop:** after one fault, does the normal image boot and stay up? Can the boot ever start the IWDG when no fault did (a stale or random "WDG1" mark after a power cycle, `LSIRDY` set for another reason)? After a fault, is there a step that runs over about 32 s without a kick (a sector erase, the USB stick update, a long menu save)?
2. **The IWDG against SWD:** with the IWDG running after a fault, does a runner row that halts the core (`restore-store`, `restore-app`, `flash-boot-test`) keep it from resetting mid-write? The runner has no `DBGMCU` freeze today (only IDCODE is read). If not, give the register and bit that freeze IWDG1 in debug, how long each write row runs, and what a reset mid-write leaves.
3. **The fault record:** are the DTCM mark at `0x2001FF0C` and the record (including word 10 at `0x20000028`) outside the stack, `.data`, `.bss` and the heap in the linker script? Does any new entry use the stack before its marker is written?
4. **NMI and the default handler:** which NMI sources can fire in normal use on this part (clock security, flash ECC), and does resetting on them lose anything? Does `Default_Handler`'s new branch catch only what it should?
5. **Flash_Program:** does the bank-swap refusal read the right register and bit before any HAL call, and is there a write path around both guards?
6. **heartbeat:** are the new `DHCSR` and `DWT_PCSR` reads truly read only (no halt, no `DEMCR` write)? Do the stage numbers it decodes match `main()`?
7. **The receive-only image:** does any of this change what `-DPMR171_RX_ONLY` does (it never starts the IWDG)?

## Report

`docs/reports/boot-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of the normal image, fix before release, or note, and its evidence (file and line, or an ELF address). List the lines of `docs/reports/rx-boot.md` and `docs/device-runs.md` that are now out of date. End with a one-line verdict.

## Leave alone

No code changes, no device calls. `bt-link` is building in the fork's Bluetooth and protocol glue; `settings-review` reads the settings-link merge.

## Done when

The report is pushed on branch `boot-review` (worktree `~/Work/pmr171-wt/boot-review` from `origin/boot-fixes` `19963b0`; the fork, read only, detached at `554de18e` in its `uhsdr/`). Hand back at most 8 lines.
