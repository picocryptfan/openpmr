# runner-diag: writes that prove they landed, a one-session restore, and the diag read

Agent: pmr171-dev, Opus high (the tool that writes the radio's flash). Call budget 35, hard: about 6 for reading, 20 for code and tests, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 15:25 UTC by the coordinator. This repository only, `tools/swd` and `docs/device-runs.md`.

## Why

On 30 Nov 2026 two things went wrong around the first receive-only run. Until `bcc2440` every write past `0x08100000` did nothing (openocd declared bank 2 only with `DUAL_BANK`), and the rows passed because the data already matched: a write must prove it landed, not only pass a read-back. Then our image cut its own power, and the stock came back only by restoring the app first with the owner holding Power, so the stock ran about 15 s on our stores (`docs/device-runs.md` plan step 8). Next, `rx-power` (`docs/reports/rx-power.md` in `~/Work/pmr171-wt/rx-power`) added a `pmr171_diag` block that the next device run must read, and the runner has no decoder for it.

## Read only

`tools/swd/run.py` (by function: `write_cmds`, the write rows' checks, `heartbeat` with an ELF), `tools/swd/standin_openocd.py`, `tools/swd/test_run.py` for the style; `docs/device-runs.md` § Plan: the receive-only image; the report above § the diag block and § Next device run must show; the fork's `pmr171_power_glue.[ch]` on branch `rx-power` in `~/Work/pmr171-wt/rx-power/uhsdr` for the struct. The ELF to test against: `~/Work/pmr171-wt/rx-power/build/uhsdr/fw-i40h7-pmr171-rx.elf`.

## What to do

1. **Writes prove they landed:** each `flash write_image erase` chunk must be followed by openocd's `wrote N bytes from file` with N the chunk's size; a missing line, 0 or a short count fails the row with "write did not land" and says which sectors. Standin tests: 0 bytes, a short count, no line, and the good case.
2. **`restore-all --write`:** one openocd session: `reset halt`, the stores (sectors 10-13), then the app (sectors 1-9), then `reset run`, so the stock never runs on our stores, for when our image can't hold power and the owner holds Power. The same guards as the other write rows (never sectors 0, 14 or 15; the backup's checksum). Change plan step 8 in `docs/device-runs.md` to use it, and the restore steps 6-7 to say when to prefer it.
3. **`diag` read row** (never halts): given the image's ELF, find `pmr171_diag` with the toolchain's `nm`, read it twice 1 s apart, check the magic, and print one line each: the reset cause bits named from RM0433 (say which names are guesses), `dim_ticks` moving or not, the backlight word, the display type and device code, the power key's pressed and seen-released bits. Refused without an ELF that has the symbol. Standin tests with a recorded block.
4. **Plan:** in `docs/device-runs.md`, a plan for the next receive-only run from the report's § Next device run must show, using the new rows; the owner taps keys, holds Power only in the step that tests the 3 s power-off, and that step comes last.
5. **Report** `docs/reports/runner-diag.md`, at most 30 lines: items with tests and commits, Next.

## Leave alone

No device calls (no openocd against the radio). The fork, firmware, the web app. `kiss-tnc` runs meanwhile in its own worktrees. Commit nothing from `vendor/` or `swd/`.

## Checks

`python3 -I -m pytest -q tools/swd` passes (142 tests before this job), plus the new ones.

## Done when

Branch `runner-diag` is pushed (worktree in the start message). Hand back at most 6 lines.
