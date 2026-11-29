# cat-trace: the stock CAT handler, traced against `firmware/cat`

Brief: `docs/briefs/cat-trace.md`. Image: the SWD backup from 0x20000, linked at 0x08020000; addresses are in that image. The ones in `cat_proto.h` (0x08068380, 0x080A5B9C) come from `FW-NEW.bin` and point at unrelated code here (0x08068200 is the network stack's TCP input). No code changed.

## Commits
- `b8d1bab` report, receive path; `5b237f8` `docs/stock-firmware.md` CAT summary; the commit holding this file: report, command table, bands.

## Receive path and CRC (confidence high unless marked)
- Ports: USB-C CDC (port 0, the power-on default), USART1 (port 1, DMA ring of 224 bytes), a third parser at 0x08094db0 (port 3; guess: network TCP). UART7 (port 2) and USART3/USART2 (port 4) set the port but feed other code (not traced). `0x2400dd1c` holds the port of the last good frame; every reply goes out on it (`0x0803b948`). Medium: which physical link each number is.
- USB: `0x0803ba64` scans one USB packet (buffer `0x2400dd24`, 520 bytes) with its parser state local, so a frame split across two packets is lost; packets of 5 bytes or fewer are skipped.
- Sync: a counter of A5 bytes that other bytes don't reset; past 3, the next non-A5 byte is LEN and LEN+1 bytes are taken (LEN, CMD, DATA, CRC). On USART1, four A5 inside a payload restart the frame.
- CRC `0x080942b8`: CRC-16/CCITT-FALSE (0x1021, init 0xFFFF, MSB first, no final XOR) over LEN, CMD, DATA, sent high byte first. Matches ours. Its length argument is 8-bit.
- Bad CRC: dropped silently, state reset, scan goes on; no reply. LEN is not range-checked.
- USART1 matches two frames by CRC value: 04 00 00 also clears the DMA ring and calls `0x08094308`; 04 00 01 calls `0x08094370` and skips the normal path.
- Hand-off `0x080945e0`: copies the frame to state `0x2405d3a0`+0x518 and queues one command at +0x517 (0x69 = none); a newer frame overwrites a waiting one. A LEN above 0x69 queues none (the check reads LEN, not CMD). The main loop runs `0x08057b28`, a 0x00-0x67 jump table; 0x68 and 0x6A-0xFF fall to its default (echo).
- Remap before the table: 0x01 data 1 -> 2 (no handler), other data -> none; 0x02 data 0/1/2 -> 3/4/5; 0x05 data 1 -> 6, other -> none; 0x07 data 0/1 -> 0/1; 0x08 -> 7 with data[0] clamped to 5..48 first. Others keep their number.
- Reply modes (epilogue 0x08058b02): a built reply with CRC; no reply; or echo: the request frame copied back with a fresh CRC, but the byte count sent is the previous reply's LEN+5 (stale, so short or padded; medium). Commands with no handler echo.

## Command table (stock against ours)
| cmd | stock | ours | verdict |
|---|---|---|---|
| 00 | TX on (`0x08094308`), reply 07 00 | replies as PTT(0) | check ours keys TX |
| 01 | data 1: echo; else nothing | replies as PTT(1) | mismatch |
| 02 | 0: as 03; 1: as 04; 2: like 04 with arg 0 | none | missing in ours |
| 03 | if state+0x64 is 0 calls `0x080579ac`; echo | no-op | mismatch (echo) |
| 04 | `0x080528b8(1)`: when +0x64 bit 0, reply cmd 02 with a 16-bit value; else none | no-op | mismatch |
| 05 | data 1: echo; else nothing | no-op | mismatch (echo) |
| 06 | echo | minimal ack | check content |
| 07 | 0: TX on, reply 07 00; 1: TX off, reply 07 01 (echo if +0x64 is 1) | set_ptt | check reply |
| 08 | level 5..48 to +0x11b (as 35), `0x080531fc`, echo | none | missing in ours |
| 09, 0A | set freq / mode, echo | set, no reply | mismatch (echo) |
| 0B | reply, 24 data bytes (`0x08052fb8`) | 24 bytes | length match; fields not compared |
| 0C | `0x0806d374`, echo | hook NULL | mismatch |
| 0D-26, 28-2A, 2C, 2F-37 | each sets one value from data[0] (26: three), echo | 3 levels wired, rest ignored; no reply | mismatch (echo; levels unwired) |
| 1D | band, echo; ignored while +0x5d set or in TX (bands below) | hook NULL | missing in ours |
| 27 | reply 27 00, sets +0x5c6 | reply 27 00 | match |
| 2B, 38, 3A-3F, 46-48, 4A-4F, 5A-5F | no handler: echo | ignored | mismatch (echo) |
| 2D | reply 2 bytes: bit 7 TX, bits 0-6 meter A; bits 0-5 meter B, bits 6-7 a state | hook NULL | missing in ours |
| 2E | reply 30 bytes (`0x0804a8c4`) | hook NULL | missing in ours; layout not traced |
| 39 | spectrum: 0x204 bytes raw, no CRC; on USART1 a 0x54-byte block | hook NULL | missing in ours |
| 40 | channel write (`0x08055d3c`), echo | write, no reply | mismatch (echo) |
| 41 | reply 26 bytes (`0x0804e050`) | 26 bytes | length match |
| 42, 43, 45, 49, 51, 52, 65 | set or act from data, echo | 43 no-op; rest none | missing in ours |
| 44 | built reply (`0x0804e0d4`) | none | missing in ours |
| 50 | `0x0804964c`, no reply | none | missing in ours |
| 53 | reply 1 byte: model id (+0x5a2) | none | missing in ours |
| 54 | reply 2 bytes; sets +0x5bd from data[1] | none | missing in ours |
| 55-59, 60-64 | two shared get/set handlers, reply 3 bytes | none | missing in ours |
| 66 | reply 5 bytes: model id, a 32-bit value from `0x0806d88c` (guess: a tick) | none | missing in ours |
| 67 | sets the model id (+0x5a2) from data[0], echo | ignored | missing in ours (a set, not a query) |

## Bands (medium)
0x1D data n: 1-11 select stock band 0-10, 12 and 13 select 12 and 13 (band 11, the 4 m slot, can't be reached; 0 wraps). Stock order: 0 160 m, 1 80 m, 2 60 m, 3 40 m, 4 30 m, 5 20 m, 6 17 m, 7 15 m, 8 12 m, 9 10 m, 10 6 m, 11 4 m, 12 2 m, 13 70 cm, 14 23 cm, 15 2200 m, 16 630 m, 17 general. Receive coverage table (0x080e6214, start + size, MHz): 160 m 1.0-3.5, 80 m 3.5-5.35, 60 m 5.35-7.0, 40 m 7.0-10.1, 30 m 10.1-14.0, 20 m 14.0-18.068, 17 m to 21.0, 15 m to 24.89, 12 m to 28.0, 10 m 28-50, 6 m 50-74, 4 m 74-118, 2 m 118-230, 70 cm 300-520. Transmit tables (0x080e6314, region variants): 160 m 1.8/1.81-2.0, 80 m 3.5-3.8/3.9/4.0, 60 m 5.332-5.405, 40 m 7.0-7.2/7.3, 30 m 10.1-10.15, 20 m 14.0-14.35, 17 m 18.068-18.168, 15 m 21.0-21.45, 12 m 24.89-24.99, 10 m 28.0-29.7, 6 m 50-54, slot 11 26-28, slot 14 70-74, 630 m 0.472-0.479, 2200 m 0.1357-0.1378; no VHF/UHF rows there. Some name labels in these tables don't fit their rows (guess: reused labels).

## Fixes for `firmware/cat` (for the next job, whole)
1. Echo the request frame (fresh CRC, its own length) for every command the table marks echo, the no-handler ones included.
2. Remap 0x01, 0x02, 0x05, 0x07, 0x08 by data byte as the stock does; 0x00 keys TX like 0x07 data 0.
3. 0x1D: map 1-11 and 12-13 as above through the per-model band table; ignore in TX.
4. Add the 0x2D, 0x53, 0x54, 0x66 replies and the 0x67 model-id set; 0x2E, 0x39, 0x44, 0x55-0x64 once their layouts are traced.
5. Correct the stock addresses in the `cat_proto.h` and `cat_dispatch.c` comments to this image's.
6. Keep our parser's better behaviour (frames split across USB packets, LEN checked) and say so in the code.

## Checks
`make -C firmware check test` exit 0 and `pytest -q` in `pmr171/` 18 passed, run again on the final commit (docs only since `b8d1bab`).

## Next
Trace the 0x0B field layout (`0x08052fb8`) against `cat_status.c`, the 0x2E block (`0x0804a8c4`), 0x39 (`0x0804d338`), 0x44 and the 0x55-0x64 handlers (`0x08058970`, `0x08058a36`); confirm 0x00, 0x06 and 0x07 against `cat_dispatch.c` lines 66-78.
