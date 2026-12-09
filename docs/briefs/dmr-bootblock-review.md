# dmr-bootblock-review: review the boot block store before it merges

Agent: pmr171-dev, Opus xhigh (review: code that writes the flash store holding the owner's keys). Call budget 60, hard: 50 for reading and checking, 10 for the report. Read only: no code changes, no builds over 1, no device, no `openocd`, no USB serial port. You may run host tests (`make -s -C firmware check test FLASH_SRC=/nonexistent` parts, `node --test web/test/`) through `tools/capped.sh`. Never guess (a hard rule since 8 Dec 2026): a finding names file:line and the input that breaks it; what you can't settle, say is not known. Written 9 Dec 2026 by the coordinator.

## What
Branch `dmr-bootblock` (worktree `/home/user/Work/pmr171-wt/dmr-bootblock`): main 73d6a1ed..HEAD, fork 7a9a124a..HEAD (`uhsdr/`). Brief `docs/briefs/dmr-bootblock.md`, report `docs/reports/dmr-bootblock.md`. Review the diff, reading around it as needed.

## Look for
1. The fork's new 2048-byte records in sectors 10-11 (`Pmr171Flash_BlobPut`/`BlobGet` and the page transfer): can any sequence (a put while the sector is full, a transfer, a power cut at each step, a bad id or length, a record that straddles) lose or corrupt an existing key record or other store content, write outside sectors 10-11, or leave the store unreadable? Can anything erase or write sectors 0, 14 or 15 or the serial EEPROM?
2. `firmware/dmrboot/` and its glue: bounds on every chunk, order and length; the SHA-256 checked before anything is stored; nothing stored on any failure; the state read honest.
3. The link messages 0xC0-0xC3: clash with other numbers on master or `docs/protocol.md`'s rules, and with the frame's sync bytes (`OPROTO_SYNC0` 0xC3) in the parser's resync; the protocol doc updated.
4. `tools/dmrboot.py` and `web/dmrboot.js`: they never write any byte of the vendor file anywhere (files, logs, errors, the repository); they read only the file named; `--send` fails safe.
5. The repository holds no vendor bytes: hashes, offsets and lengths only (check the rolling sums the tool keeps, and every test vector).
6. Tests: do they fail for the faults they name?

## Report
`docs/reports/dmr-bootblock-review.md` on the branch, at most 30 lines: findings ranked (must fix before merge, should fix, note), each with file:line and the breaking input; what you could not settle. Commit and push it. Hand back at most 4 lines.
