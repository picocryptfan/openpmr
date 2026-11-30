# kiss-tnc report

Running record of the `kiss-tnc` job (brief `docs/briefs/kiss-tnc.md`).

## Done
- Item 1, the split: `firmware/packet/kissport.[ch]` and btmod's FEND split, commit (see git log, "KISS on a shared port"). Tests: `test_kissport` (17 checks), `test_btmod` KISS block.

## Next
Fork glue: USB and Bluetooth KISS paths in `pmr171_oproto_glue.c`, `Pmr171Aprs_SendKiss` and the KISS TNC setting (548), decoded frames out as KISS.
