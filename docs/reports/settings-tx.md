# settings-tx: OUT-BAND-EN recall rule and VOX on USB audio

Brief: `docs/briefs/settings-tx.md`. Running record, kept current.

## Done

1. Band-recall rule, portable: `firmware/bandpull/` (`bandpull_apply`), host test `test/test_bandpull.c` (inside, below, above, another band, both edges, rule off, no edges, a band under 3 kHz wide). Commit: see below.
2. `firmware/vox/` (portable C11), host test `test/test_vox.c`: the threshold both ways, the hang, no key with another source, at 0, or with VOX off; release when VOX is turned off, the source changes, USB drops or the stream stops while keyed; a refused key-up (TX lock, region lock, RX-only) is asked once and not retried until the level falls; a trip or the TX timer clears the request; another path's TX is left alone.

## Next

Fork glue (item 3): `pmr171_vox_glue.[ch]`, config ids from 505, menu entries, the band change and recall hooks; then the builds and the checks.
