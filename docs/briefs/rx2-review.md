# rx2-review: is the second receive-only image safe to flash

Agent: pmr171-dev, Opus xhigh (a review before a flash). Call budget 34, hard: about 26 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 15:55 UTC by the coordinator. Read only, both repositories.

## Why

The first receive-only image (fork `eab2844b`, `docs/reports/rx-review.md`) booted to a black screen and cut its own power within about a second, so the stock was restored only with the owner holding Power (`docs/device-runs.md` step 8). `rx-power` (`docs/reports/rx-power.md`) holds PC13 first thing in `main`, powers off only on a 3 s hold of PC8 (a guess) after a release, and adds the `pmr171_diag` block. The next image is fork `5580785f` (main `a841d61`): 76 fork commits since `eab2844b`, among them `aprs-tx` and `rx-power`. `runner-diag` (`docs/reports/runner-diag.md`, main `5dbe9c3`) changed the runner's write rows and added `restore-all` and `diag`.

## Read

- `docs/reports/rx-review.md` (what was checked last time; don't redo what hasn't changed), `docs/reports/rx-power.md`, `docs/reports/runner-diag.md`, `docs/device-runs.md` (the rx-power plan).
- Fork: `git diff eab2844b 5580785f` in `uhsdr/`, by file, and the code it reaches. Main: `git diff 7f098ea a841d61 -- firmware tools/swd tools/build-uhsdr.sh`.
- The ELF: `~/Work/pmr171-open-source/build/flash/rx-5580785f.elf`, copied there by the coordinator when the merge check ends (about 16:15 UTC). If it's missing when you need it, wait with a capped loop (`for i in $(seq 90); do [ -f F ] && break; sleep 20; done`), and say so if it never came. Use `nm` and `objdump` to confirm what's linked.

## Questions, each answered yes or no with the evidence

1. **TX:** since `eab2844b`, does any newly linked path switch to TX, drive a TX-side pin, start the DAC towards TX or send the BK4819 a TX write? Cover the APRS beacon and link-sent packet, KISS if present, and every send `-DPMR171_RX_ONLY` should refuse.
2. **Power:** after the change, can the image cut its own power with no hand on the radio (PC8 floating, held low or high, or another key's line)? Can it fail to power off at all? Then what turns it off: the 3 s hold, the battery, or a restore? Is PC13 driven before anything that can stall or fault?
3. **Flash and EEPROM:** still nothing that erases or writes sector 0, 14 or 15, or the serial EEPROM? Do the new code's settings (ids up to 547) fit the store's bound?
4. **Stalls and the diag block:** does `pmr171_diag` get written early enough to tell a stall, a reset loop and a dark backlight apart? Can its writes fault? Does the `diag` row read the right address and decode every field the right way?
5. **Runner:** can `restore-all --write` or any changed write row touch sector 0, 14 or 15? Does "wrote N bytes" catch a write that didn't land? Is the rx-power plan in a safe order, with the restore verified and Power held only where the plan says?

## Report

`docs/reports/rx2-review.md`, at most 50 lines. Each finding has a severity: blocks the flash, fix before release, or note, with its evidence (file and line, or an ELF address). End with a one-line verdict: safe to flash as built, or not until the blocking findings are fixed.

## Leave alone

No code changes, no device calls, no builds.

## Done when

The report is pushed on branch `rx2-review` (worktree `~/Work/pmr171-wt/rx2-review` from local `master`, fork detached at `5580785f` in its `uhsdr/`). Hand back at most 8 lines.
