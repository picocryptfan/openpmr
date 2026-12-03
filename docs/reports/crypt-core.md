# crypt-core report (hop-crypt job 1)

Branch `crypt-core`, from master d114d19. 3 Dec 2026.

1. **Monocypher** (3a42608): submodule `firmware/third_party/monocypher` at tag 4.0.3 (15 Jun 2026, the latest release), dual-licensed CC0-1.0 or BSD-2-Clause (its `LICENCE.md`).
2. **`firmware/crypt/`** (3f08b72), C11, no allocation, no globals but the label table and HKDF's zero salt; every stack buffer holding key material is wiped before return. API: `crypt_sha512`, `crypt_hmac_sha512`, `crypt_pbkdf2_sha512` (ours, on Monocypher's HMAC), `crypt_hkdf_sha512` (RFC 5869; empty salt = 64 zeros), `crypt_chacha20` (96-bit nonce, block counter in, next counter out, NULL input gives bare keystream), `crypt_poly1305`, `crypt_seal`/`crypt_open` (RFC 8439 AEAD, one Monocypher `init_ietf` context per message; a failed open returns -1 and zeroes the plaintext buffer), `crypt_master` (salt `pmr171-hc1/` + net name of 0-12 bytes, 200 000 iterations, 32 bytes), `crypt_subkey` (by enum), `crypt_sub_label`, `crypt_key_id` (big-endian first 2 bytes of `id`), `crypt_wipe`.
3. **Test 1** (41e0d4a): `tools/crypt_vectors.py` writes `firmware/test/vectors/crypt.json`, 27 vectors, one JSON object a line, bytes in hex: SHA-512 3 (FIPS 180-4 "abc" and 896-bit, empty), HMAC 7 (RFC 4231 cases 1-7), PBKDF2 6, HKDF 4 (RFC 5869 inputs over SHA-512), ChaCha20 3, Poly1305 1, AEAD 1 (RFC 8439 2.3.2, 2.4.2, 2.6.2, 2.5.2, 2.8.2), key scheme 2 pairs (ids D789, 0B57). The script asserts the published FIPS and RFC 4231 case 1 digests. `test_crypt`: 108 checks, 0 failed: every vector, in-place seal, opens failing on a flipped tag, ciphertext and AD bit with the plaintext left zero, wipes leaving zeros, block-counter continuity and block 2^32-1, the scheme's limits. Makefile: a block of its own before `clean:`, with `test: run-crypt` and `check: check-crypt` as separate lines, so the shared lists are untouched.
4. **Size and time** (41e0d4a, `make -C firmware crypt-size`, our M7 flags at the fork's -O2, objects and a partial link with `--gc-sections`, no image): crypt.o 1042 B; with the Monocypher sections it reaches 7323 B text, 0 data and bss. ChaCha20, Poly1305 and AEAD about 2.6 KiB (the design's 2-3 KiB holds); SHA-512 and HMAC about 3.5 KiB. Deepest stack: `crypt_pbkdf2_sha512` 864 B. PBKDF2 at 200 000 iterations: 1.1 s on the host (i5-8365U). M7: not measured (no device, no simulator here); guess 8-20 s at 480 MHz, from published plain-C SHA-512 figures on Cortex-M4 (100-150 cycles a byte) and 3 compressions an iteration.

Full suite (`make -s -C firmware check test`): not run. The merge-check lock stayed busy past the 590 s wait, so per the brief it was not retried. `test_crypt` and `check-crypt` pass on 41e0d4a.

## The design, checked
- PBKDF2's 3-6 s on the radio is likely 2-3 times low (a guess until measured, item 4).
- §2 doesn't say HKDF's salt or info. Chosen: empty salt, info the bare label (`voice` ...), 32 bytes. The web app must match.
- Chosen: an empty passphrase is refused (-1, master zeroed); a net name over 12 bytes too.
- The HKDF vectors check the C against our own Python HKDF, not an outside one; the web test's WebCrypto HKDF is the independent check.

## Next
0. Run `make -s -C firmware check test` on this branch once the merge-check lock is free (at the merge).
1. PBKDF2 with the HMAC's inner and outer SHA-512 states computed once (2 compressions an iteration, not 3: a third off); it needs Monocypher's SHA-512 calls instead of its HMAC, so the brief's "on Monocypher's HMAC" needs the coordinator's word.
2. Measure PBKDF2 on the radio (DWT cycle count) before the iteration count is fixed.
3. Test 1's web half reads the same `crypt.json`.
