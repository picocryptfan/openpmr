# proto-14 report

Branch `proto-14` (from `sstv-send`, c8e09ce), pushed. Fork not changed.

1. Protocol 1.4: minor raised to 4 in `firmware/oproto/oproto.h` (`OPROTO_MINOR`), `web/oproto.js` (`VERSION`), `pmr171/pmr171/oproto.py` (`MINOR`), and `docs/protocol.md` (title and version line). The version line had the satellite messages under 1.3; they now sit with SSTV under "1.4 added ...". Commit "Protocol 1.4: ...". `test_one_version` passes.
2. Python codec: SAT_LIST (ask or slots), SAT_SET, SAT_CLEAR, SAT_CTL, SAT_STATE (0xAA-0xAE; SAT_CLEAR is in the doc, so added too), SSTV_ROW, SSTV_SEND, SSTV_PUT, SSTV_TX (0xB0-0xB3), `CAP_SAT` (bit 25), `CAP_SSTV` (bit 26), value checks as the C decoder makes them, `needs_control` (SAT_CTL and SSTV_SEND need control unless action 0), `CONTROL_TYPES`.
3. Tests: 12 new vectors in `SPECS` (every new message, both SAT_LIST forms, SAT_CTL and SSTV_SEND stop forms) and `test_sat_sstv_control_and_values`. `firmware/oproto/vectors.json` regenerated (the shared file; the C test decodes and re-encodes each vector, so every message is checked against the C codec's bytes).
4. Results: pytest 36 passed; C `test_oproto` 92 good vectors, 62 bad, 0 failed; node web tests see the result line below.
5. Not done (not asked): Python codec still lacks 0xA0-0xA9 (key slots, HOP_STATE, NOISE_STATE and the rest); `vectors.json`'s "protocol" field still says 1.1; `web/test/crypthop.test.js` has a HELLO_ACK with minor 3 (harmless).

Next: nothing owed.
