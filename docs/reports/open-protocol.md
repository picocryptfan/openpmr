# open-protocol: the spec, its codec on the radio and in Python

Job of 29 Nov 2026 (brief `docs/briefs/open-protocol.md`), branch `open-protocol`. Host code and docs only: no fork, no build, no device.

## Commits
`a182b1b` spec; `31dbb08` `firmware/oproto`, its test, the Python codec, its tests and the shared vectors; then the spec follow-up, the coverage links and this report (`git log`).

## Items
1. `docs/protocol.md` (94 lines): frame, decoder rules, sharing a port with the stock CAT, handshake and capability bits, listen-only and control, 27 message types with byte layouts, the spectrum reducer, link budgets and flow control, TX safety, the RTS rule, versioning.
2. `firmware/oproto/oproto.[ch]` (C11, no allocation): CRC, frame encoder, byte-at-a-time decoder with resync and a 500 ms idle drop, payload encode and decode for every type, the radio's link (HELLO first, version, direction and control gates, PING answered, dispatch through `on_msg`, `on_ptt_drop`, `send`), keep-alive, reducer, stream budget, `oproto_link_wants` for the USB split. Test `firmware/test/test_oproto.c`, 0 failed: each type framed, decoded and framed again to the same bytes; a truncated frame (idle drop, and cut inside a stream), a bad CRC, length 1025 refused at once, two good frames inside a false start and garbage; unknown type 0x7F answered with ERROR 1 naming its type and sequence; a radio type sent to the radio; hello first; another major; listen-only PTT and STATE_SET refused; stock A5 A5 bytes not claimed and making no traffic; keep-alive not dropped at 999 ms, dropped at 1000, a repeat moving it, other messages not keeping it up, across the counter's wrap; the operator taking control back, BYE and close while keyed; the reducer at 512 and 32 points (and 100, a non-divisor; 31 and 513 refused); the Bluetooth budget. Mutation check: four deliberate faults (drop at > not >=, reducer without the max, a repeat not refreshing, resync not rescanning) gave 7, 34, 1 and 2 failures.
3. `pmr171/pmr171/oproto.py` (client codec, the same decoder and checks) and `pmr171/tests/test_oproto.py` (12 tests). `firmware/oproto/vectors.json`: 30 good vectors covering all 27 types, 4 bad (bad CRC, length 1025, truncated, a stock A5 A5 frame), one a line so the C test reads it without a JSON library. Python checks encode, decode and that the file matches what `tests/test_oproto.py` writes when run as a script; C decodes each and frames it again to the same bytes. The package's `__init__.py` is unchanged.
4. `docs/coverage.md`: the brief says rows 51 and 75, but no row lists 75 and there is no notes column; the two rows roadmap 51 and 75 describe (spectrum and waterfall on a big screen, browser panel) now link the spec in their "radio supplies" cell.

## Choices and why
- Sync `C3 5A`: not A5 (stock CAT) or `--` (stock text path), not ASCII, not BCD (no FT-817 frequency parameter), not FE (CI-V); 0x5A is 0xA5 inverted. CRC-16/CCITT-FALSE as the stock CAT; every field little-endian.
- Payload at most 1024: a 512-point frame is 535 bytes, 10 ms of 48 kHz mono 963. RAM about 2.1 KB a link (decoder 1032, send 1032).
- Reducer: the largest of each run, so a one-bin CW carrier or FT8 signal survives at any count; the mean loses 6 dB at 128 points, decimation misses it.
- Keep-alive: repeat every 250 ms, drop 1000 ms after the last; only PTT repeats count. Rides out three lost repeats and 100-200 ms link stalls, and caps a carrier from a dead link at 1 s.
- Accept on the radio, not a pairing code: consent by the person at the radio, at the time, seeing who and which link; no secret to type or keep, no flash write per client. Cost: remote use (55) needs an answer.
- Value checks only on what a client sends; what the radio sends may grow in a minor version.
- Bluetooth streams kept under 8 000 B/s (70 % of 115200 8N1): 512 points up to 14 a second, 256 up to 28.

## RTS rule for the glue job (`docs/protocol.md` §6.5)
RTS never keys when the port opens: a line-state request raising DTR is an opening, and RTS keys only on a low-to-high change at least 500 ms after DTR rose, DTR still high. From the first HELLO on USB until DTR falls, RTS keys nothing. RTS or DTR falling unkeys at once; RTS PTT stays behind the same TX check. A host test of the rule ships with the glue.

## Code size
`size` on the host object (x86-64, -O2): text 13 851 B. Cortex-M7 `-Os -mthumb`: text 4 368 B. No data or bss: the state lives in the caller's `struct oproto_link`.

## Checks
On `a0174bf` (the last code and docs commit; this line is docs only): `make -C firmware check test` exit 0, cores compile clean, every suite passed, oproto 0 failed (vectors 30 good, 4 bad); si5351 and flash store skipped (no `uhsdr/` in this worktree, as the Makefile allows). `make -C firmware hamlib`: 33 passed, 0 failed (6 answers differ from the radio, the same count as before this job). `pytest -q` in `pmr171/`: 28 passed.

## To check in the glue job
- No FT-817 command UHSDR's driver reads takes 0xC3 as its first parameter.
- Hamlib lowers RTS after opening when its PTT is RTS.

## Questions for the owner
1. Remote use (roadmap 55): keep asking on the radio for every connection (recommended until 55 is designed), or later allow a remembered client the operator can revoke? With no answer, every connection asks.
2. USB at the desk: the prompt shows each time the web app connects over USB. Keep it (recommended), or skip it on USB only? The brief makes it a rule no setting removes, so only your word changes it.
3. Virtual RTS PTT: keep it behind the rule above (recommended), or also make it a setting, off by default?

## Next
The fork glue on USB: the receive split through `oproto_link_wants`, the RTS rule with its test, PTT through `RadioManagement_Request_TxOn`, the accept prompt on the screen, SPECTRUM from UHSDR's 512 points through `oproto_reduce`. Then the web app on Web Serial, its codec tested against `firmware/oproto/vectors.json`.
