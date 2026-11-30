# save-poll: catching the stock's settings save from the runner

Brief: `docs/briefs/save-poll.md`. Branch `save-poll`. Code `f59f7e5`; docs in their own commit.

## What the row does
- `tools/swd/run.py save-poll [--cap S] [--power-off] [--store-dir D]`: a read row. The usual guards, then one openocd session running a Tcl loop on the running core: every 20 ms it reads the store byte (`0x2405D3A0 + 0x24E`) and the copy's header (`0x2405D994`, 2 bytes) with `read_memory`, and echoes each read with `clock milliseconds`. No `halt`, `reset` or register reads.
- The press line (`press now: long-press MENU, then long-press MENU again`, or `power off now: press the power key as usual`) is printed when the first poll line arrives, so the loop is already polling (openocd's output is read as it comes).
- A save is the byte at `0xAA` at least once, then `0x00`. Then the loop dumps the copy twice and reads the store byte again; a pair counts only if both dumps match and the byte still reads `0x00`. The header must pass `eeprom-cache`'s check (type 13 or 15-19, byte 1 `0x00`).
- Saved as `calib-<UTC>/eeprom-cache.bin` (mode 600) with `eeprom-cache.bin.sha256`, under `--store-dir` (default `~/Work/pmr171-re/swd`); refused if the folder exists. Summary: path, 16 hash digits, store byte, header type. The record keeps openocd's output (each poll's time, store byte and header bytes, no copy values), the byte's changes and each pair's result in UTC.
- `check_ops` for this row accepts only `init`, `shutdown` and the loop text, matched whole with only the temp folder, the cap and the pair count free.

## Exits
0 saved; 1 openocd error or the target lost before a save (or, without `--power-off`, before the pair); 2 refused (guards, a store byte other than `0x00`/`0xAA`, a failing header, `--cap` outside 1-600); 3 the reads differ or the byte left `0x00` between them; 4 no finished save within the cap (never `0xAA`, or stuck there); 5 with `--power-off`, no matching pair before the target went away. With `--power-off` the loop keeps taking pairs after the save (a second save turns the byte back to `0xAA`, and pairs then are skipped) until a read fails or 100 pairs are taken; the last matching pair is kept.

## Defaults chosen
- Poll interval 20 ms (the shortest save, 0.1 s at 256 B pages, still gives about five polls at `0xAA`); 100 pairs at most with `--power-off` (several seconds, past the 1 s window); openocd timeout cap + 60 s.
- Any read failure after a caught save ends a `--power-off` loop, not only the text "unable to connect".
- "device-run-1 step 3" read as row 3 of `docs/device-runs.md`'s order for the first session (it was `eeprom-cache`); now `save-poll`, with `eeprom-cache` kept as the fallback.

## Tests
- The stand-in runs the real loop in `jimsh` (Jim Tcl, the dialect OpenOCD uses), with `read_memory`, `dump_image`, `echo`, `sleep` and `clock` stubbed from the test's scenario; the tests skip if `jimsh` is missing.
- New: saved (`0x00` → `0xAA` → `0x00`), nothing pressed and stuck at `0xAA` (exit 4), bytes `0x05` and `0x10` (2), byte back at `0xAA` after the pair (3), three failing headers (2), reads differ (3), `--power-off` keeping the last of two pairs across a second save (0), `--power-off` with no matching pair or a failure mid-pair (5), target lost before a save (1), `check_ops` refusing a halt or reset inserted in the loop and the shared bad list, `--cap` bounds, `--power-off` on another row.

- On `7e7e9fa`: `tools/swd` 93 passed (78 before, 15 new), `pmr171` 32 passed, `run.py save-poll --help` with no probe exit 0.

## What the stand-in can't test
- OpenOCD's own `read_memory` (0.12 or later needed) and `dump_image` on a running H7, their speed, and whether `echo` output arrives line by line.
- The D-cache: the copy is in AXI SRAM; if the stock leaves lines dirty in the M7's D-cache, both SWD reads see the same stale RAM and match. Check the saved copy against what the stock shows, as for `eeprom-cache`.
- The real timing of A1's and B1's saves, and what reads return as power drops (a garbage store byte during power-off would give exit 2).

## Docs
- `docs/device-runs.md`: the row, the exception to the plain-forms rule, and order row 3.

## Next
- The coordinator merges and runs the row with the owner at the radio.
