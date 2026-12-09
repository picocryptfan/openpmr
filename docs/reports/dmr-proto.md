# dmr-proto: the SCT3258 packet layer and call state machine (DMR job 1)

Brief `docs/briefs/dmr-proto.md`; branch `dmr-proto` from `dmr` 93bbdd09; fork, radio and `docs/dmr-design.md` untouched. Sources: the maker's SCT3258 datasheet and CT3258 packet document (read, not copied) and the stock bytes in the design.

## Files (7df6b727, af11c789)
- `firmware/dmr/dmr_pkt.{h,c}`: build (header, length, type, fields checked against the table for length, packet type and who sends them; parity field; pad), parse (start, length cap, pad, parity id and byte), field walk, reply check (echo 00, refused code, ACK 17 02-06, query answers), reply time-outs (40 ms; 80 voice and data, 1 s codec, 3 s vocoder), id and BCD helpers. Field table: 33 ids, the frequency-free ones DMR needs first.
- `firmware/dmr/dmr_call.{h,c}`: off, reset, wait, need boot, boot, configure (4 version queries, call option, colour code, slot, own id, called id, full LC, receive groups, vocoder and gains if set, carrier ready), idle, receive, TX request, TX, TX stop, hang, fault. Glue hooks: reset, write, read, clock. The boot block is handed in at need boot, written at once, never kept. Fault holds RSTN low so the chip can't send.
- `firmware/test/test_dmr.c`, `firmware/Makefile` (`-Idmr`, `DMRP` in check, `build/test_dmr` built and run).

## Tests
- test_dmr: 143 checks, 0 failed (af11c789). Vectors: the datasheet boot reply, the stock carrier-ready packet; all else made up.
- Each edit taken out, the run failed (57 edits, scripted in job scratch): start bytes; pad in build and parse; parity byte, check and id; field length, packet type, host-only, read refused, parity enable alone, length cap, field past end, empty packet, room; ACK error, refused echo, query length, reply times, BCD range; channel ranges (cc, slot, ids, groups, call start data), time 0; reset hold, release and wait; no read before boot; boot size, boot time-out, 17 00; fault holds reset; configure time-out, refused, versions kept, a report is not a reply; call match to receive, reports keep a call, carrier lost to hang, receive time-out, hang time, receive only from idle or hang; PTT busy, call start to TX, refused and timed out (both send call stop), unkey in TX request and TX, call stop time-out and refused, TX time-out timer, abort sends call stop in the same call; set channel only from idle or hang and without the queries; off holds reset; clock wrap.
- Full `make -s -C firmware check test FLASH_SRC=/nonexistent` on af11c789 (started 11:53 UTC, done by 12:08): cores compile clean, every suite ran to the last (kbdrx glue), no make error or FAIL line; the flash store suite skipped, as FLASH_SRC=/nonexistent asks.

## Not known (a comment at each field; none used as fact)
- Which fields the stock sends and in what order: our configure order is our own. DMR_CALL_START: the table says 4 bytes, its section the id alone (both allowed; ours sends the id alone unless the channel gives 3 data bytes). DMR_GROUP_ID: table 0x36, section 0x29. DMR_CALL_SLOT: the document names bit 3 twice; only the slot (bits 1-0) is set. CALL_STOP and CARRIER_READY: type 0 or 5 (the stock sent carrier ready as 5). DATA_FRAME in a type 5 packet: the table cell is cut off.
- Parity: whether the length counts one or both parity bytes, and whether replies carry it; parity stays off (the chip's reset default). 0x2F is both the parity id and SYNC_MISS_CNT's.
- Query answers: assumed to start with the query's id like every other reply; the document shows none. What a read (type bit 5) request carries: reads are refused. Whether the chip reports the caller's ids unasked.
- Reset hold, wait after reset, boot reply time, poll rate: the caller sets them from measurement (none has a default). Boot block byte order: the datasheet's boot section says low byte first, the design says words most significant byte first (the glue's to settle; this module writes the bytes as given).

Defaults chosen: PTT refused while receiving or configuring; a refused or timed-out call start sends call stop; abort only acts in TX states; 17 00 outside boot is not taken as a reply.

Design changes proposed (not made): framing: add that a query's answer carries data, errors come as 17 02-06, and 17 0A means a message went out. TX section: a fault holds RSTN low. Note the byte-order conflict above. Ask `dmr-static-2` for the stock's DMR_CALL_START, DMR_GROUP_ID and DMR_CALL_SLOT bytes.

Next: job 3 `dmr-bootblock` (no device); `dmr-static-2`'s findings settle the not-known list above.
