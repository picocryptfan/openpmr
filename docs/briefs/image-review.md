# image-review: is the normal image with settings-fork, fm-fixes and settings-tx safe to flash

Agent: pmr171-dev, Opus xhigh (a review of a path that keys TX with no hand on the radio, pins driven from new code, and interrupt work, before an image with them is flashed). Call budget 32, hard: about 24 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 09:33 UTC by the coordinator. Read only, both repositories.

## Why

Three merges reached the normal image without an independent read: `settings-fork` (lights, fan, auto-sleep; `docs/reports/settings-fork.md`), `fm-fixes` (FM and MUSIC sharing one audio line, the expander hold; `docs/reports/fm-fixes.md`) and `settings-tx` (VOX on USB audio, the band-pull rule; `docs/reports/settings-tx.md`). VOX keys TX with no hand on the radio.

## Read

- The three reports, then each merge's diff: `git log --merges --oneline -8` here and in `uhsdr/` names them (`Merge settings-fork`, `Merge fm-fixes`, `Merge settings-tx`); read `git diff <merge>^1 <merge>`.
- Whatever code those reach: `pmr171_txpolicy_glue.c` and the TX entry CAT TX uses, the protection trip path, UHSDR's audio interrupt, `firmware/expander`, `docs/pin-map.md` and `docs/hardware-reference.md` (PG12).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree, after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`.

## Questions, each answered yes or no with the evidence

1. **VOX:** can it key TX without the TX check, while USB audio isn't the TX source, after USB drops, past the TOT, after a protection trip or a refused key-up, or in the `-DPMR171_RX_ONLY` image? Does USB silence ever key? Is the default threshold (50, percent of full-scale peak) one a PC's usual digital-mode level reaches, and is 1 on the stock's scale comparable?
2. **Band pull:** can it move the frequency during TX, or widen what TX can reach?
3. **The 1500 Hz tick:** what runs in the audio interrupt? Does it touch the I2C or expander bus the main loop also uses, and how long does it take against the interrupt's budget?
4. **PG12:** `settings-fork` drives it as the fan output; the hardware reference lists it as an interrupt input. What does the stock set it to (from the docs, not new disassembly)? If another chip drives it, what does our output do to it? Does the pin check know it?
5. **The expander hold:** while FM holds exp 5 bits 9 and 13, can a refused `expander_set` be one the TX trip, the RF path or the PA needs? Can the FM and MUSIC owner leave the receiver's audio route broken or stuck?
6. **Store and flash:** do ids 495-499, 505-507 and 513-522 overlap or change an existing default? Can anything new write flash sectors 0, 14 or 15 or the serial EEPROM?
7. **Checks:** do the pin, layout and EEPROM checks cover these changes? Name one change each would miss, if there is one.

## Report

`docs/reports/image-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, and its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls.

## Done when

The report is pushed on branch `image-review` (worktree `~/Work/pmr171-wt/image-review` from local `master` holding all three merges; the fork, read only, at its `uhsdr/`). Hand back at most 8 lines.
