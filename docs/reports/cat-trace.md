# cat-trace: the stock CAT handler, traced against `firmware/cat`

Brief: `docs/briefs/cat-trace.md`. Image: the SWD backup from 0x20000, linked at 0x08020000 (V3.7.6 on the radio). All addresses below are in that image; the addresses in `cat_proto.h` (0x08068380, 0x080A5B9C) are from `FW-NEW.bin` and point at unrelated code here (0x08068200 is the network stack's TCP input).

## Commits

- (this file, running record)

## Receive path (confidence high unless marked)

- Ports: USB-C CDC (port 0, the power-on default), USART1 (port 1, DMA ring 224 bytes), and a third stream parser at 0x08094db0 (port 3, guess: network TCP). UART7 (port 2) and USART3/USART2 (port 4) set the port but feed other code (not traced). `0x2400dd1c` holds the port of the last good frame; every reply goes out on that port (`0x0803b948`, jump on it). Medium: which physical link each number is.
- USB: `0x0803ba64` scans one received USB packet (buffer `0x2400dd24`, 520 bytes) with all parser state local, so a frame split across two USB packets is dropped; packets of 5 bytes or fewer are ignored by this parser.
- Sync: an A5 counter that non-A5 bytes do not reset; when it passes 3 the parser restarts at the next non-A5 byte, which is LEN. A5 bytes inside a frame count too, so four A5 in a payload restart the frame (USART1 path). Then LEN+1 bytes are taken (LEN, CMD, DATA, CRC).
- CRC: `0x080942b8`, CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, MSB first, no final XOR), over LEN, CMD, DATA (LEN-1 bytes), sent high byte first. Matches ours. The length argument is 8-bit.
- Bad CRC: the frame is dropped silently, state reset, scan carries on; no reply. No check that LEN is sane beyond the 8-bit count.
- USART1 special cases, matched by CRC value: frame 04 00 00 (cmd 0x00, data 0) also resets the DMA ring and calls `0x08094308`; frame 04 00 01 calls `0x08094370` and queues internal command 1 without the normal path.
- Hand-off: `0x080945e0` copies the frame to a state block (`0x2405d3a0` + 0x518) and queues one command at +0x517 (0x69 = none); one command waits at a time, a newer frame overwrites it. A frame whose LEN byte is above 0x69 is queued as none (the check reads LEN, not CMD: a stock slip). The main loop runs `0x08057b28`, a 0x00-0x67 jump table.
- Wire to internal remap before the table: 0x01 data 1 -> 2 (no handler), else none; 0x02 data 0/1/2 -> 3/4/5; 0x05 data 1 -> 6, else none; 0x07 data 0 -> 0, data 1 -> 1; 0x08 -> 7 with data[0] clamped to 5..48 stored first; every other command keeps its number.
- Table entries with no handler (do nothing, no reply): 02 08 2B 38 3A-3F 46-48 4A-4F 5A-5F; 55-59 and 62-64 share one handler, 60-61 another.

## Next

Decode the handlers per command (jump table at 0x08057b4e) into the command table.
