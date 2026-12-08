# js8-hb: CQ and HB lines as JS8Call's heartbeat frames

Brief `docs/briefs/js8-hb.md`. Running record; final at the end of the job.

- Reference: `firmware/test/js8_hb_ref.sh` builds JS8Call's own `varicode.cpp`, `jsc*.cpp` and `decodedtext.cpp` (Qt 6 Core, host) and writes `test/data/js8_hb_ref.txt` (49 forms) and `js8_corpus_ref.txt` (332 lines): JS8Call's frames and `message()` per line. Run on the host, not tables derived by hand.
- Next: tests on today's code (expect fails), then the port in `js8_build` and `js8_frame_line`.
