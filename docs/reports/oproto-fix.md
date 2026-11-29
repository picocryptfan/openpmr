# oproto-fix: the link's PTT path fixed, its state machine as a host-tested module

Job of 29 Nov 2026 (brief `docs/briefs/oproto-fix.md`), branch `oproto-fix` here and in the fork. Running record; final at the end.

## Done
- `firmware/opctl/` (new): access, prompt and PTT as a state machine over a real `oproto_link`; `test/test_opctl.c` runs every case of the review's plan twice, the second time across the tick's wrap. Mutation check: 15 of 15 mutations caught (`/tmp` script, not committed). `firmware/oproto`: a HELLO now drops the link's PTT and sets listen-only before HELLO_ACK (3a).

## Next
Fork glue: wire opctl in, findings 1 and 2, the glue notes, the filter set, the scale; builds; report.
