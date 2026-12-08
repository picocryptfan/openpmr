# store-v2: the combined store (CHS2), flash-design job 1

Running record, Opus high, written 8 Dec 2026 UTC. Not final.

- Design vs code: §3 names the magic "CHS2", §4.4 wants a v1 build to open the new store read only. A v1 build applies that rule only to a "CHS1" header of another layout, so CHS2 keeps the magic "CHS1" with layout byte 0x82 (`chs2.h`).
- CHS2 is a new file beside CHS1 (`firmware/chanstore/chs2.[ch]`); `chanstore.c` stays unchanged as the v1 writer the tests use to build a v1 radio's store.

Next: run test_chs2, then the glue, the wrappers in `uhsdr_flash.c` and guard 12-13.
