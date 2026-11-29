# oproto-usb: the open protocol on the USB serial port, beside the stock CAT

Job of 29 Nov 2026 (brief `docs/briefs/oproto-usb.md`), branches `oproto-usb` here and in the fork. No device, no flashing.

## Commits
- here: RTS rule and its host test (see `git log`)

## Items
2. RTS rule: `firmware/rtsrule/rtsrule.[ch]`, test `firmware/test/test_rtsrule.c` (0 failed): an opening in one request and in two, a rise 499 ms and 500 ms after DTR, a late rise keying, RTS held, RTS falling and DTR falling unkeying at once, DTR low (RTS never keys), DTR rising with RTS high, a HELLO unkeying and blocking until DTR falls, reopening, the port gone, the tick wrap.

## Next
Fork glue: the receive split, the virtual RTS PTT through the rule, PTT and the accept prompt, state and the spectrum.
