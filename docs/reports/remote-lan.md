# Remote over the LAN, part 1: the app's server (remote-lan)

21 Dec 2026, job 9 part 1 of the USB control plan (#237, §3 and §4 job 9). Branch `remote-lan` from `origin/app-hub` 69777f7b (#250). No radio, no firmware build. Fixes for the review of #259: the section below.

## Done (24a884d7, 8e450aeb; review fixes a64cbc90 tests, 95cb52f8 and 88dca64d fixes; fcfafd0b points 10, 11 and 14 and the late-unkey latch)
- `app/src/remote.rs`: a server, off until the app's `remote_start` command starts it (port 7171 unless given), stopped by `remote_stop`. TLS 1.3 only (rustls with ring) with a self-signed certificate (rcgen) made on the first start and kept in the app's config dir; the remote pins its SHA-256 (`Remote::connect` refuses any other certificate: "pin mismatch"). After the WebSocket handshake the remote sends one JSON text message, `hello` or `pair`, with its 32-byte device key; from then on each binary message is exactly one protocol frame, both ways (anything else drops the connection). A remote is then a hub client like the page. Only LAN peers are answered (private, link-local or loopback IPv4; unique-local, link-local or loopback IPv6), at most 16 connections at once, WebSocket messages and frames at most 2 KiB.
- Pairing records in the config dir, `remote-pairs.json`, created mode 0600 (the TLS key too), written to a temporary file and renamed: the SHA-256 of the device key (never the key), name (16 characters), role (full or guest), expiry (Unix s, 0 never). A file that doesn't parse stops the start. Made only by the radio's pair prompt (`radio_pair`: PAIR through the hub as a client of the person at the computer; a yes only on its own PAIR_RESULT 0; its ERROR or a lost link is a no) or by a confirm at the computer (`PairBy::Computer`, a callback). One pairing at a time: another is told "busy". A yes at the radio pairs a guest whatever the device asked; full only by the computer's confirm. `remote_list`, `remote_revoke` (by name or key hash; live sessions of that device are dropped first, then the records written), also while the server is off: one store for every start.
- Roles in the hub (`hub.rs`: `Level`, `Grant`, `attach_remote`, `remote_rule`), before the page or the radio sees a frame, each refusal an ERROR with the type, sequence and a reason byte (`hub::why`). Every remote: no REMOTE or PAIR of its own, no KEY_SET (ERROR 15), no flashing (FW_UPDATE, UPDATE_*), no KEY (`REMOTE_KEY_FOR_FULL`, false: the one place to open it to full), no SET_* on the rows that switch the radio off. A guest also: no settings (SET_*, MEM_SET, CHAN_SET, KEY_CLEAR, TIME_SET), no PAIR_LIST or PAIR_REVOKE, no JS8 automatic replies, and nothing outside the reads and `GUEST_MAY` (PTT, STATE_SET, TEXT_SEND, AUDIO, FT8_CTL, FT8_SEND, PACKET, JS8_TABLE, JS8_CTL, JS8_SEND, KEY_LIST, SAT_LIST, SAT_CTL, SSTV_SEND, SSTV_PUT): any other type is ERROR 16, reason 7.
- Guest cap and expiry: a guest's session ends `guest_session` (1 h) after its record's first session (a reconnect doesn't restart it), and its record expires `guest_record` (24 h) after pairing.
- Link rules: a closed or cut connection detaches the client at once (PTT off); stopped repeats unkey at 1000 ms; no message for 10 s drops it; 256 frames not taken drops it. A sequence must rise (ERROR 3, reason 0xE1). After the hub ends a remote's key-up, or the radio ends it (PTT_STATE off: a trip, the TX timer, the operator), its PTT on is ERROR 9, reason 0xE2, until it sends PTT off. FT8, JS8 (sends and automatic replies), TEXT_SEND and PACKET sends a remote started are stopped when it goes or loses control, unless another client replaced them.
- The hub keeps a PAIR's route 65 s, never reuses its sequence meanwhile, and never sends a PAIR_RESULT to every client.

## Review of #259: each point (rank 1: 1-4, rank 2: 5-8, rank 3: 9-16)
Fixed in 95cb52f8 (88dca64d undoes a formatter run over untouched lines); each has a test in a64cbc90, run there first.
1. Fixed: PAIR's route 65 s, no PAIR_RESULT to all, one pairing at a time, ERROR or Lost is a no. #250 alone: no (a late PAIR_RESULT goes to all, hub.rs:402 on `app-hub`, but only the page and rigctld's HubLink get it, and neither stores a pairing).
2. Fixed: sends stopped on detach and on loss of hold. #250 alone: no (rigctld sends no FT8, JS8 or text; the page's end closes the hub with BYE, hub.rs `close`, and the radio stops FT8 on lost control, protocol FT8_TX stop 5).
3. Fixed: PTT_STATE off latches the remote that held the key-up. #250 alone: no (the page drops its repeats on PTT_STATE off, web/link.js:158; rigctld's `repeat_ptt` stops, hub.rs:550 on `app-hub`).
4. Fixed: (a) sessions dropped before the write; (b) find and going live under the store's lock, which revoke takes; (c) one store for every start, and no write after stop. #250 alone: no (remote.rs only).
5. Fixed: KEY refused from every remote, in one constant. 6. Fixed: flashing refused from every remote until job 10. 7. Fixed: the radio's yes pairs a guest. 8. Fixed: the guest allow-list. #250 alone, 5-8: no (`remote_rule` applies to paired remotes only).
9. Fixed: peers outside the LAN ranges are closed unanswered (100.64.0.0/10, a VPN's shared range, among them). Binding one interface is part 2's setting.
10. Fixed: 16 connections, 2 KiB limits; one 5 s deadline for TLS, the WebSocket upgrade and the hello together (fcfafd0b: `Timed` in remote.rs).
11. Fixed: one pairing at a time, ERROR ends the wait; a back-off per address (fcfafd0b): after a refused pairing, a key that isn't paired, a bad key or no hello, that address is answered "wait" for 5 s, doubled for each further failure up to 5 min, cleared by a success. A paired device behind the same address waits too.
12. Fixed: created 0600. Windows: no access list set (the config folder's own).
13. Fixed: a constant-time compare of the hex hashes.
14. Fixed: list and revoke with the server off; a revoke also takes the device off the radio's own list (fcfafd0b: `radio_revoke`, PAIR_LIST finds its slots by device id, PAIR_REVOKE each, per protocol 1.10 on `pair-prompt`). It needs the radio connected and the app holding control: otherwise `remote_revoke` gives the reason in `radio_error`, the radio's entry stays, and nothing retries it later.
15. Fixed: the cap counts from the first session (in memory: an app restart starts it again); a records file that doesn't parse stops the start.
16. Fixed: rustls's `logging` feature dropped. Not done: `cargo audit` (not installed here).
#250 alone, 9-16: no (remote.rs and Cargo.toml only).

## Defaults I chose
Port 7171; guest session 1 h; guest record 24 h, full records never expire; queue 256 frames; idle 10 s; TLS 1.3 only; the device id from SHA-256 of the key hash; 16 connections; 2 KiB messages; a back-off of 5 s per address, doubled to 5 min at most; 2 s for each radio answer in a revoke; reason 7 for a type outside the guest list; JS8_CTL, SAT_CTL, PACKET and SSTV in the guest list as operating; FLASH_READ, FT8_CLOCK, FT8_STATION, LOG_ADD, SAT_SET and SAT_CLEAR left out of it.

## Dependencies (Cargo.lock gained 25 packages)
Direct: rustls 0.23.49 (ring, std), ring 0.17.14, rcgen 0.13.2 (crypto, ring), tungstenite 0.24.0 (handshake); serde_json moved from dev to normal. New in the lock: block-buffer, cpufeatures, crypto-common, data-encoding, digest 0.10, generic-array, getrandom 0.2, ppv-lite86, rand 0.8, rand_chacha, rand_core, rcgen, ring, rustls, rustls-pki-types, rustls-webpki, sha1, subtle, tungstenite, untrusted, utf-8, yasna, zerocopy, zerocopy-derive, zeroize. ring builds C and assembly with the cc crate; aws-lc-rs (rustls's default, CMake) was left out. rustls marks ring's provider deprecated because it has no post-quantum key exchange: recorded traffic could be read later by a quantum computer, if one comes. Whether that matters for a LAN link is the owner's call.

## Tests
Before the fixes (8e450aeb): 68 passed, 0 failed. The review fixes (95cb52f8, 88dca64d) have not been compiled or run: a merge check (check-226, started 19:08 UTC) still ran at 20:29 UTC, past the brief's 30-minute wait, and the job's call budget ran out. For the coordinator, in order: (1) the new tests on the tests-only commit, `git archive a64cbc90 | tar -x -C DIR && cd DIR/app && ../tools/capped.sh 8G timeout 2400 nice cargo test --no-fail-fast remote`: 10 should fail (the 8 new ones and the changed guest and full tests); (2) on the head, `cd app && ../tools/capped.sh 8G timeout 2400 nice cargo test --no-fail-fast`: 77 tests (68 plus 9 new), all should pass. Neither result is known.

fcfafd0b adds 4 tests (81 in all): `a_client_trickling_its_handshake_is_closed_at_the_deadline`, `failed_pairings_and_unknown_keys_back_off_per_address`, `a_revoke_takes_the_device_off_the_radios_list`, `a_late_unkey_answer_never_latches_the_next_key_up`. Before the fix the first and last fail on their asserts; the other two can't compile (`Config::backoff`, `radio_revoke` are new). None run here: the coordinator's queue runs `cargo test`. `cargo check --tests` on fcfafd0b: not run (a merge check, check-226, held the machine past the job's calls; started 20:53 UTC, still running 21:08 UTC).

## Not done, and found
- The REMOTE message is not sent: the radio sees one USB session for every hub client. REMOTE when a remote takes control and HELLO when the page takes it back is part 2, with a radio row.
- The guest power cap (plan §3) is not built: PAIR has no field for it.
- Fixed (fcfafd0b): a PTT_STATE off as asked (reason 0) that comes before the current key-up's PTT_STATE on answers an earlier unkey (the radio answers in order), so it no longer ends that key-up or latches the remote, and the hub's 1 s lapse covers it again. A refusal (reason 1) or any other reason still latches. Not checked here: whether the page (web/link.js:158 drops its repeats on PTT_STATE off) is hit by a late one.
- The protocol doc's §2 6 lives on `pair-prompt`; it says nothing yet of the guest allow-list or flashing refused from full.

## Part 2
1. The page: the setting (on, port, interface), the pin and a pairing code to show, the list and revoke, the confirm at the computer (and a guest made full there).
2. The remote side in our app: pin entry, device key kept in its config dir, the dashboard over `Remote`, PING every 2 s, PTT repeats.
3. REMOTE on lend to a remote, HELLO on take-back; the guest power cap; the page's revoke showing `radio_error`; protocol doc for the hello and pair messages.
4. Radio rows: control from a second computer on the LAN, receive rows, the remote cut while keyed (unkeyed within 1 s, read by the probe).

## Next
The coordinator: the review of the fixes, then the merge check.
