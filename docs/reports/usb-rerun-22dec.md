# usb-rerun-22dec: a test image for re-running the USB rows

Branch `usb-rerun-22dec`, from `sitting-22dec` (0913646b), 21 Dec 2026. A test image, never merged; no pull request.

## What's in it
Merge commits, in this order:
- ef12bcf5 `steps-30` (fc13f3d8, holds the 38db6c9e fix): link STATE_SET and the app take power steps 1-30 (#214). No conflicts.
- 9ec16e1a `rx-fixes` (5812f6e4): 0x23 and 0x24 stores and read-backs (#254). No conflicts.
- fcca7bfe `bye-handoff` (4bd4d33b): a link BYE queued ahead of CAT bytes goes first (#258). One conflict, below.
- 35747b57 `tuner-bit` (a101c273): 0x0B d21 bit 6 is the tuner setting (#261). No conflicts.
- 4648c473: `test_byeusb_glue.c` declares `rx_in`, the counter cat-unkey added to `pmr_ring_put`; without it the test, cut from the merged glue, didn't build.

## Conflict
`pmr171_cat_glue.c`, `cat_usb_service`, two hunks. Kept both sides: bye-handoff's `hold` (stop draining USB CAT bytes while a link BYE waits, and skip `pmr_frame_poll`) with sitting-22dec's cat-unkey loop bound (`head`, the snapshot taken with the fall) and its `cat_dtr_gone(false)`. `cat_dtr_gone` runs every pass, held or not: it only unkeys a USB key-up whose bytes came before the DTR fall, and the held bytes don't change that. No host test cuts `cat_usb_service`, so this merge is checked only on the radio.

## Tests (host, on 4648c473)
test_setstate_glue, test_cat, test_catmode (64751 checks), test_oproto, test_byeusb_glue, test_rtsrule, test_kissport (23 checks), test_catptt_glue, test_catfreq_glue: all pass, 0 failed. On 35747b57, test_byeusb_glue failed to build (the `rx_in` above); the other eight passed. No full suite (the merge-check queue runs it); no firmware build (the coordinator builds and installs).

## Rows a radio run should repeat
- `tools/usbctl` R1, R2, R4, R6 (the brief's names; `tools/usbctl` isn't in this tree, so the rows weren't read here).
- The power step at 26-30 over the link and CAT, read back (#214).
- 0x23 and 0x24 read-backs (#254).
- The first CAT frame after a link BYE (#258), and a DTR fall during a held BYE.
- The Hamlib TUNER rows, with 0x0B d21 bit 6 read before and after each TUNE press (`docs/test-plan-usb.md`, the Tune row).
