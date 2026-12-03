# crypt-keys report (hop-crypt job 2)

Branch `crypt-keys` (main and fork), from master 4bab65f and fork 5d7ae9d7. 3 Dec 2026.

1. **PBKDF2** (1dcbd30): HMAC's inner and outer SHA-512 states hashed once from the padded key (Monocypher's SHA-512 calls), 2 compressions an iteration, not 3. Sliced form: `crypt_pbkdf2_init`, `crypt_pbkdf2_step(ctx, n)` (returns what's left), `crypt_pbkdf2_finish`, and `crypt_master_init` for the master; `crypt_master` runs on it. Host time for 200 000 (i5-8365U, -O2): 1.02 s before, 0.65 s after; same key id. `test_crypt`: 126 checks, 0 failed (108 before; all 27 `crypt.json` vectors, slices of 1, 7, 997, 4999, 5000, 100000 against the one-shot, finish too early refused).

## Next
- Item 2 (slots), then 3-6.
