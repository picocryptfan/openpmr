# keys: report

Stopped early: the owner paused all work at call 10 of 70 (28 Nov 2026). No code written, no build run.

## Commits

- `pmr171-open-source` `keys`: this report only (docs).
- `pmr171-uhsdr` `keys`: none (branch unchanged from `origin/pmr171` 348e1fab).

## Findings so far

- `~/Work/pmr171-re/vendor/PMR-171/FW-NEW.bin` is not the image on the radio: it differs
  from `swd/dump-*/flash_2M.bin` at offset `0x20000` from byte 5 on. Trace the dump, as the
  brief says. Confidence: checked with `cmp`.
- `~/Work/pmr171-re/tools/ana.py` (func, around, callers, callees, xref, const, jt) can run
  on the dump: slice the dump from `0x20000` into a scratch file, import `fw_disasm` and set
  both `FD.IMG` and `FD.FW.__init__.__defaults__` to that file (the default path is bound
  when the module loads), run with `~/Work/.venv/bin/python -I` (system Python has no
  capstone) from a scratch folder holding an empty `work/` for the cache. The cache build
  ran to the end (exit 0, 0m23.277s wall time); the scratch copy and cache were then deleted.
- No stock fact from item 1 is traced yet: the matrix scan `0x0808f2a0`, the six-key table
  `0x080eb1cc`, the polling function `0x0806dcfc` and the encoder (PB5/PB4 guess) are still
  as `docs/reports/board-io.md` left them.

## Not done

Items 1-4 of the brief, and all of its Checks.

## Next

Start the job again from the brief, using the wrapper above in a scratch folder named for
the job: build the cache (`q.py rebuild`, run detached, it may take minutes), then
`func 0x0808f2a0; func 0x0806dcfc; xref 0x080eb1cc` and follow item 1.
