# cat-resync: real CAT polls are not lost inside a false frame

Brief: `~/.local/state/openpmr/briefs/cat-resync.md` (21 Dec 2026). Branch `cat-resync`, from `cat-idle` 59ee0d83 (#219, not merged). No radio.

## What changed (4f5e933d)

- `firmware/cat/cat_proto.c`: a frame whose CRC fails is still handed on with `crc_ok` false, then only its first sync byte is dropped and the hunt goes on from the next byte, as a bad LEN already did. A real frame among its bytes (polls that a false header's LEN took in) is found and answered.
- New `cat_parser_next()`: the next frame already in the buffer, with no new byte. One byte can now complete several frames (the false one and every poll inside it), and `cat_parser_feed` returns one at a time. `cat_rx` (`cat_dispatch.c`) calls it after each frame until it returns false, so the buffer is drained and `len` is right when `cat_rx` returns; the glue reads `len == 0` as "between frames" (`pmr171_cat_glue.c:934`, `:958`).
- A handed-out frame's bytes stay in front of the rest (new field `skip`) and are moved out at the next call, so `out->data` stays valid until then, as the header always said. Before, the frame was moved out before returning, which could overwrite its data if bytes followed it in the buffer.
- A bad LEN no longer returns at once: the hunt goes on in the same call, since a frame behind it may already be whole.
- Junk under 4 bytes goes at once (new `sync_prefix`): a byte that can't start a sync run is dropped at once, not when the 4th byte comes. Without it, the 1 to 3 tail bytes of a rescanned bad frame could keep `len` above 0 until the 500 ms idle drop, holding USB's `pmr_open` and RS-232's `rs232_frame` routing that long.
- Bad-CRC result: kept. The dispatcher still gets the frame with `crc_ok` false and drops it unanswered (`cat_dispatch.c:199`). Nothing counts bad CRCs in `firmware/cat` or the glue (a search for `crc_ok` finds only that line), so there is no counter to keep.

## Goal 2: taking an inner good frame before the false frame is whole

Not built; I don't think it is worth it.
- Gain: only less delay. With this fix every poll inside a false header is answered, but only once the false frame's 5 + LEN bytes have come: at most 110 bytes (LEN 0x69), 13 status polls of 8 bytes. The time that takes depends on the host's poll rate.
- Cost: a real frame whose data holds 8 bytes that make a whole frame with a good CRC (4 sync bytes, LEN, command, CRC) would be split, and the inner command run. The longest data a real frame can have is LEN 0x69 - 3 = 102 bytes, and 0x40's channel record is 32 bytes, so an inner frame fits. In random data the chance at each position is at most 2^-48 (2^-32 for the sync run, 2^-16 for the CRC), but host-written data such as a channel name is not random. An inner PTT key-down would key TX from a real frame's data. With the fix as built, an inner frame runs only after the outer frame's CRC has failed, so it was never a real frame.
- It would also mean scanning up to 110 held bytes for sync runs on every byte that comes while a frame is open.

## Tests (code on 4f5e933d)

- `firmware/build/test_cat`: all passed, with the new `t_resync`: a LEN 0x60 header, then 30 polls 10 ms apart through `cat_rx` with a clock. Polls 1 to 11 are held, the 12th completes the false frame and all 12 are answered, and polls 13 to 30 are each answered at once; `len` is 0 at the end. The same with every byte in its own `cat_rx` call on Bluetooth: 20 polls, 20 replies. A bad-CRC 0x3A frame holding a SET_FREQ and a poll: three frames in order, the 0x3A with `crc_ok` false, then the SET_FREQ with its data intact while the poll still followed it in the buffer, then the poll; through `cat_rx`, two replies and no reply for the 0x3A. With a good CRC the 0x3A is taken whole and only echoed (unchanged). One junk byte leaves `len` 0; A5 then 7E leaves the 7E.
- Before the fix: the same `test_cat.c` built against 59ee0d83's `cat_proto.[ch]` and `cat_dispatch.c` (with `cat_parser_next` stubbed to false) fails 9 checks, all in `t_resync`: 0 replies instead of 12 at the 12th poll, 20 polls giving 8 replies in the byte-at-a-time run, the inner frames not found, junk kept. Every older check passed on both.
- `test_catmode` (64751 checks), `test_catfreq_glue`, `test_catptt_glue`, `test_modeset_glue`, `test_modekey_glue`: all passed.
- usbctl's catsim rows (`tools/usbctl/test_usbctl.py -k catsim`, from `usb-run-3` at 2fc6c9a7, run from a copy outside the worktree with `PYTHONPATH` set to its `pmr171/`): 7 passed, 1 failed, `test_catsim_cat_rows[argv0]`: "R2 FAIL: 8/12 modes read back (CW-L reads CW; WFM, PKT, DMR and CAT values above 9 leave the mode)". The same row fails the same way against catsim built from 59ee0d83, so it is not this change: usb-run-3's R2 expects mode handling `cat-idle` lacks.
- Firmware: see Build below.

## Review fix: the idle hunt (5af2c449; brief `cat-resync-2.md`, Aram's review)

- `cat_parser_feed_at`: at the idle point only the stale frame's first sync byte is dropped and the rest hunted by `parse`, the bad-CRC path; every complete frame is handed out (the first by `feed_at`, the rest by `cat_parser_next`), then what is still incomplete is dropped and the new byte taken (new fields `pend`, `pend_byte`). A caller that stops before `cat_parser_next` returns false has the hunt ended at its next byte, the waiting byte first.
- New `t_idle_hunt` in `test_cat`: LEN 0x60 + PTT off (07 d0 1) + 500 ms quiet + one byte hands out the PTT off, keeps the byte, and the rest of a poll after it is answered; two frames and a partial behind the header give PTT off then poll, partial dropped; 499 ms quiet still holds; a caller stopping early still gets the bytes in order. All pass on 5af2c449.
- Two #219 checks change, because the brief's goal makes them: `t_idle`'s "a poll inside the gap is held" now counts 2 polls (the held one answered late at the gap), and its `cat_rx` case 2 replies, not 1. Both failed before the change to the expected count, and no other check did. The brief said the idle cases stay unchanged; the coordinator should confirm the new counts.
- Not changed: the glue's own idle drops (`pmr_frame_poll`, `rs232_poll`) still drop everything held (not in the brief).
- Tests on 5af2c449: `test_cat` all passed; `test_catmode` 64751 checks, 0 failed. Built and run while a merge check ran (only these two binaries). Firmware build: the coordinator's.

## Build

`tools/build-uhsdr.sh firmware-pmr171`, started 13:12 UTC on 4f5e933d: it waited on a running merge check until 13:21 UTC, when the call budget ran out, and I stopped it (process group 3655203) so it would not sit on the build lock. Not built: result not known.

## Findings for later

- Late replies come in a burst: after a false header, up to 13 replies to polls the host sent while it was held come at once, and the commands among them run late, in the order sent. A host that pairs each reply with its last command would be off by that many until it flushes its input. Whether the PMR-171 Hamlib backend flushes before each command is not known; its source would settle it.
- The idle drop (`cat_parser_feed_at`, and the glue's `pmr_frame_poll` and `rs232_poll`) still drops everything held, polls inside included. Rescanning instead would answer a poll held behind a false header from a host polling slower than 500 ms, at least 500 ms late. Not done here: it would change `t_idle`'s "a poll inside the gap is held" case, which the brief keeps.

## Docs made out of date

- `docs/reports/cat-idle.md`, Findings for later, first point: this change answers those polls, late. The report is a record of that job, so it is left as it is.

## Next

Draft pull request #225 into `cat-idle` is open. Left: `tools/build-uhsdr.sh firmware-pmr171` on this branch once no merge check runs; then review.
