# rx-review: is the receive-only image safe to flash on the owner's radio

Agent: pmr171-dev, Opus xhigh (a review before a flash). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 by the coordinator. Read only, both repositories.

## Why

`rx-boot` (`docs/reports/rx-boot.md`) builds the full UHSDR image with `-DPMR171_RX_ONLY` for its first run on the radio. Before the owner's OK is asked for, an independent read checks the claims that matter if they're wrong: the radio could transmit, lose its calibration or stock store, or stall where nobody can tell why.

## Read

- `docs/reports/rx-boot.md` and the `rx-boot` diffs in both repositories (`git diff d879a81 7f098ea`, and in `uhsdr/` `git diff ff037c18 eab2844b`; both are merged, so the branch ranges are empty).
- Whatever code those diffs reach. Use the ELF (`~/Work/pmr171-wt/rx-boot/build/uhsdr/fw-i40h7-pmr171-rx.elf`, built by `rx-boot` from fork `eab2844b`, the same tree as the merged fork; `arm-none-eabi-objdump`, `nm`) to confirm what's linked, not only the source.

## Questions, each answered yes or no with the evidence

1. **TX:** can any path in the linked image switch to TX? Cover PTT, CAT, the link, the tune key, the VSWR scan, CW, VOX, DMR, a menu and a timer. Can any path drive a TX-side pin (`docs/pin-map.md`, TX-side rows), start the DAC, or send the BK4819 a TX write?
2. **Flash:** can the image erase or write sector 0, 14 or 15, or write the serial EEPROM? Which sectors can it write, and does the device plan's restore cover each one?
3. **Stalls:** does every boot stage before the main loop record where it is? Does every fault handler fill the fault record? Can a watchdog or a reset loop make the radio unusable until the restore?
4. **The checks:** do the pin, layout and EEPROM checks really cover the RX image? Name one change each would miss, if there is one.
5. **The device plan:** is it in a safe order? Is the restore verified? Does any owner step risk a key-up or a long press the stock reads as an app (`docs/hardware-reference.md`, stock single-key TX actions)?

## Report

`docs/reports/rx-review.md`, at most 50 lines. Each finding has a severity: blocks the flash, fix before release, or note. Each also gives its evidence (file and line, or an address in the ELF). End with a one-line verdict: safe to flash as built, or not until the blocking findings are fixed.

## Leave alone

No code changes, no device calls, no builds unless the ELF is missing. In that case, run `tools/build-uhsdr.sh firmware-pmr171-rx` once, after the wait in `docs/briefs/rx-boot.md` § Checks.

## Done when

The report is pushed on branch `rx-review` (worktree `~/Work/pmr171-wt/rx-review` from local `master`, the `rx-boot` merge `dc372e3` or later). Hand back at most 8 lines.
