# cat-idle: the CAT parser recovers from a bad header

Brief: `cat-idle` (21 Dec 2026). Branch `cat-idle`, from master `a299ea5f`. No radio.

## How each link recovered before this change

The parser (`firmware/cat/cat_proto.c`) had no time in it: a header with LEN 255 waited for 260 bytes, whatever the gap.

- USB (`pmr171_cat_glue.c`, `pmr_frame_poll`): the glue already drops a partial frame left idle `PMR171_FRAME_IDLE_MS` (500 ms), and resets the parser when the port disconnects. The brief says the USB parser resets only on disconnect; the code has the idle drop too.
- RS-232 (`rs232_poll`): the same 500 ms drop in the glue.
- Bluetooth (`Pmr171Cat_BtFeed`, `firmware/btmod`): no drop. btmod lets its split go after `FRAME_IDLE_MS` (500 ms), but the CAT parser keeps the partial frame, and nothing resets `parser[CAT_IF_BT]`; the next A5 frame is appended to it. Bluetooth recovered only once LEN bytes had come. From reading the code; not run on the radio.
- `tools/catsim`: no drop (what #215's L6 row found).

## What changed (commit 48f906cb)

1. `cat_parser_feed_at(p, byte, now_ms, out)`: a partial frame whose last byte is `CAT_IDLE_MS` or more old is dropped before the byte is taken; the parser then hunts for a fresh sync. `cat_parser_feed` is unchanged (no time, no drop).
2. `struct cat_radio_ops` gains `now_ms`; `cat_rx` uses `cat_parser_feed_at` when it is set, `cat_parser_feed` when NULL (as before). The glue sets it to `HAL_GetTick`, so all three links get the drop; catsim sets a monotonic clock.
3. `CAT_MAX_LEN` 0x69: a header with a larger LEN drops its first sync byte at once and the hunt goes on.

Defaults chosen:
- Gap 500 ms. `docs/stock-firmware.md` gives no figure; the stock scans each USB packet with its state local (cat-trace), so it has no gap to copy. 500 ms is the figure the glue (USB, RS-232) and btmod (Bluetooth) already use, so the radio's USB and RS-232 behaviour stays as it was. On the slowest link, RS-232 at 9600 8N1, a byte takes 1.04 ms and the longest real frame (0x40's channel write, 40 bytes) 42 ms whole, so a gap this long never splits a real frame, and it leaves room for main-loop pauses between the radio's reads of its receive rings (their length on the radio is not known).
- LEN cap 0x69: the stock queues no frame with a LEN above 0x69 (cat-trace, hand-off 0x080945e0), and `remap()` drops them too, but for commands 1, 2, 5, 7 and 8, whose handlers read only data[0]. The longest data any handler reads is 0x40's 32 bytes (LEN 35).

## What a good frame does

Unchanged, but for two frames no sender we know of sends:
- A frame of command 1, 2, 5, 7 or 8 with LEN above 0x69 (103 or more data bytes) was acted on; it is now dropped.
- A sync run of more than four A5 waited for LEN 0xA5 (165) before; it now syncs on the last four, as #215's `raw_guard` already expects of the radio.

## Tests (on 48f906cb)

- `firmware/build/test_cat`: all passed, with the new `t_idle`: LEN 255 dropped at once and the next poll answered with no gap; a LEN 0x60 header holds a poll inside the gap and the first poll after it is answered; a poll split 499 ms apart at 1 ms a byte, across the clock's wrap, parses, and split 500 ms apart is dropped; a bad CRC is still handed on as `crc_ok` false and the next poll parses; six A5 sync; LEN 0x69 parses and 0x6A is dropped; `cat_rx` with `now_ms` drops after the gap, without it holds as before.
- #215's catsim rows (`tools/usbctl/test_usbctl.py -k catsim`, from `usb-run` at 138e7959) against catsim built from 48f906cb: 7 passed, L6 and the rig path included.
- `make -C firmware hamlib`: 33 passed, 0 failed of 33; 6 answers differ from the radio, the figure earlier reports give (`cat-spectrum.md`).
- The tests in `t_idle` use the new call, so they don't build on the old code; the failure before the fix is #215's L6 on the old catsim, not rerun here.
- Firmware build (`tools/build-uhsdr.sh firmware-pmr171`): started 07:30 UTC on 48f906cb, waited on a merge check, then compiled; still running when the call budget ran out (pid 2912198, its build in process group 2912200, log `cat-idle/build.log` in the session's scratchpad). Result not known.

## Brought up to date (cat-idle-2, 22 Dec 2026)

- Merge of master (6aed806b, 77 commits) as e4944e0c: no conflicts.
- On e4944e0c: `firmware/build/test_cat` all passed (built with `make -B`). catsim built from e4944e0c; the runner's tests on `usbctl-levels` at f42ef671 run against it unchanged, from a copy (`git archive f42ef671 tools pmr171` into the job folder, this catsim at its `firmware/build/catsim`, the path the test file takes from its own place): `pytest tools/usbctl/test_usbctl.py -k catsim` 7 passed, 1 failed. L6 passed; the rig path passed. R2 failed (8/12 modes): the case expects the radio's mode map, catsim keeps the mode as sent, the known case `docs/reports/usb-run.md` (on `usb-run`) leaves to the coordinator; not this change.
- Same copy against catsim built from master 6aed806b: 6 passed, 2 failed: R2 as above, and L6 (LinkLost: no 0x0B reply, 6 failed checks). So L6 fails before the change and passes after it.
- Not run: `make -C firmware hamlib` and the firmware build (the coordinator builds after this job).

## The 500 ms and 0x69 checked

- Longest frame: the stock queues no frame with LEN above 0x69 (`cat-trace.md`, hand-off 0x080945e0); a LEN 0x69 frame is 110 bytes, about 115 ms at 9600 8N1, under the gap. The longest data a handler reads is LEN 35 (40 bytes, 42 ms).
- Polling: the runner's poll row, L8, polls at 1 Hz (the row list in `usb-run.md`); the idle drop only empties a partial frame, and a whole poll leaves the parser empty, so a poll every second or slower is never cut. The longest gap inside one frame the runner sends is L6's split write, 50 ms apart; L6's partial frame waits 600 ms and must be dropped. 500 ms sits between them and matches the glue's `PMR171_FRAME_IDLE_MS` and btmod's `FRAME_IDLE_MS` (both 500).
- The 0x69 cap is what L6 needs: with the idle drop alone, a LEN 255 header takes the good polls sent inside 500 ms. Its cost is the case under "What a good frame does": the stock acts on commands 1, 2, 5, 7 and 8 above LEN 0x69 (`cat-fix.md`); no sender we know of sends one. Nothing changed.

## Findings for later

- A host polling faster than every 500 ms keeps a bogus header with a LEN up to 0x69 alive: its polls are taken as the frame's bytes until 110 bytes have come (about 13 status polls), then the CRC fails and the hunt goes on. The glue's USB drop has the same limit. A smaller gap would shorten it, at the cost of the margin above.
- The glue's own drops (`pmr_frame_poll`, `rs232_poll`) still run; they also end the glue's `pmr_open` and `rs232_frame` routing, so they stay.

## Docs made out of date

None found: `docs/reports/cat-trace.md` describes the stock only.

## Next

The coordinator's firmware build (`tools/build-uhsdr.sh firmware-pmr171`) and `make -C firmware hamlib` on the branch head; #219 is ready for review.
