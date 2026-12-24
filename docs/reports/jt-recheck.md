# jt-recheck: switch case and row numbers in the stock docs, in table order

Brief: `docs/briefs/jt-recheck.md`. Static reading of the V3.7.2 app with `tools/stock-ana.sh cases` and the linear listing in STOCK_ANA_DIR (outside the repository) (corrected 23 Dec 2026: the backup is V3.7.2). Docs and `tools/stockana/graph.py` only; no device, no build. Written 29 Nov 2026 UTC.

## Result

No case, row or index number cited in `docs/stock-firmware.md`, `docs/findings.md` or the trace reports is wrong when read in table order. settings-trace-4's sorted-list error had already been replaced by settings-trace-5 § 0, and its one address left (TX-EN's step at `0x08043d58`) lies in SET case 2. Three reports get a correction line under the title: radio-trace and start-trace (which switch holds the app cases), gps-trace (GPS_TRANS is row 0x13 only). No pending brief (serial-glue, rx-config, cw-cat, cat-spectrum, settings-fork, broadcast-fm) cites a switch number: none to fix.

## Switches checked

| tbb/tbh | dispatches | numbers checked | wrong (old to new) |
|---|---|---|---|
| `0x08043cf0` (step `0x08043ce0`), cmp 22 | SET rows on `ts+0x5b2` | all 23 of settings-trace-5 § 0 (fields and ranges read per case, e.g. 9 FAN-EN-TEMP max 70 default 45); trace-3 row 20 Factory Reset; trace-5 row 19 `0x08044048`; trace-4 TX-EN `0x08043d58` (case 2); 21 FW-VERSION = default | none |
| `0x0804ce9c` (draw `0x0804ce88`), cmp 22 | SET values | row 19 `0x0804d208` (trace-5's `0x0804d20a` is inside it); 21 = default | none |
| `0x080592c4`, cmp 11 | app list selection, icon order | radio-trace's 0-11 (targets `0x08053dd0`, `0x0805914c`, `0x08058de4`, `0x08058d28`, `0x08058f08`, `0x08059098`, `0x08059204`; 0, 2, 9 test `ts+0xaf`; 10 tests bit 0x10; 5 = common exit `0x08059390`); stock-firmware MESSAGE index 5 | none; radio-trace put the list under the close dispatcher (correction line) |
| `0x0805945c` (close `0x08059430`), cmp 31 after `subs #1` | mask value `ts+0x64` 1-32 | the bits radio-trace names | none |
| `0x08057b4a` (CAT loop `0x08057b28`), cmp 103 | queued index `ts+0x517` | cat-trace and spectrum-trace commands 00, 03, 04, 0B, 0C, 2E, 39, 40, 41, 44, 50, 55-59, 60-64, 66: each case calls the handler named | none |
| `0x080945e8` (hand-off `0x080945e0`), cmp 7 after `subs r3, r2, #1` | CMD 01-08 to a queue index | 01 data 1 to 2 (default, echo); 02 data 0/1/2 to 3/4/5; 05 data 1 to 6; 07 data 0/1 to 0/1 (TX on, TX off); 08 to 7 (`0x080531fc`, level 5-48 to `+0x11b`). So cat-trace's 01-08 rows hold, through this remap | none |
| `0x08047a0c` (MODE long `0x080479fc`), cmp 6 | mode group | no number cited | not applicable |
| `0x08085c66` (`0x08085c54`), cmp 18 | dmr-trace's "19-case dispatcher" | the count: cases 0-18 | none |

Not switch numbers (left as they are): band indexes (data tables), the fan table row, System Info rows, tone index 56, `0x0806d418` index arguments.

## Tool fix (`tools/stockana/graph.py`, `cases`)

`cases` numbered offset switches as if the index were the register: on `0x0805945c` case 0 is `ts+0x64` = 1, on `0x0804d3ec` and `0x0804d4e0` case 0 is 6. It now prints the offset (`index is r3 - 1: case n is r3 = n+1`) for `subs rm, #k`, `subs rm, rn, #k`, `adds rm, #k`, and `sub.w`/`add.w #-1`, and finds a `cmp.w rm, #imm8` bound (high registers too: `0x08086250` used to say "no 16-bit cmp found", now cmp 10 after `add.w lr, lr, #-1`). Checked on those four and the hand-off against the listing.

## Checks

`make -s -C firmware check test` on `9faf65a`: exit 0, 7 suites ok with 0 failures; si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. 26 of 30 calls.

## Commits

`4d6aced` `cases` offset and `cmp.w` fix; `9faf65a` correction lines in radio-trace, start-trace, gps-trace, findings line, this report; the next commit, this report's checks.

## Next

None for this job: the coordinator merges `jt-recheck`; no brief needs a number fixed.
