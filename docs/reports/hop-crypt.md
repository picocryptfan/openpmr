# hop-crypt: the open designs for frequency hopping and encryption (roadmap 42, 43)

Branch `hop-crypt`, design `docs/hop-crypt-design.md` (153 lines) in `8eb186e`. Docs only, no code, no device. Check: `wc -l` only, as the brief says.

- Cipher: ChaCha20-Poly1305 (RFC 8439), Monocypher (CC0 or BSD-2-Clause) on the radio, noble-ciphers (MIT) in the browser. The H743 has no AES unit, ChaCha20 is constant time in plain C with a third of AES-GCM's code, and one function serves voice (keystream, no tag) and data (sealed). AES-GCM's only gain is native WebCrypto, and only the LAN session needs the cipher in the browser.
- Key: PBKDF2-HMAC-SHA-512 (200 000 rounds, salt = label + net name) to a master, HKDF-SHA-512 sub-keys per use, 16-bit key id shown as hex, four slots in the config store (sectors 10-11). Nonce = 64-bit random session per key-up or message + 32-bit counter, so nothing is stored and a power-off can't repeat one.
- Dwell: 20-60 ms in receive, 30-100 ms in transmit, so 1-50 hops a second, default 10, with the hop set kept inside one hop cell. Sure: the relay cost (40-44 ms per filter change, static reading, two anchors) and the SPI4 PLL write timing (about 0.1 ms, static reading, word count a guess). Guesses: PLL lock 0.05-1 ms, BK4819 lock 0.5-5 ms, DSP settling 2-5 ms, TX ramp 2-4 ms. Soft I2C 0.2-0.5 ms an expander is an estimate. Nothing measured.
- Time base: GPS pulse when fitted, else the app's time, else the transmitting radio's own clock, sent in sync bursts on a keyed rendezvous channel. Two radios need neither GPS nor an app.
- Defaults I chose: Crypt off, Hop off, rate 10, Target ID 0 (everyone), LAN seal off, Hop hold 30 s, keys write-only to the radio (KEY_LIST gives names and ids only).

Jobs in order: 1 crypt-core (small, host only); 2 crypt-keys (medium, a flash to time PBKDF2); 3 hop-core (medium, host only); 4 crypt-data (medium, on air); 5 crypt-voice (medium-large, on air); 6 hop-rf (medium, device timing then TX hops); 7 hop-sync (medium, a GPS module for GPS sync); 8 freedv-hop (small, host); 9 crypt-link (after the LAN link); 10 later: JS8, CW groups, Stock order.

Questions for the owner:
1. On-air tests between two of our radios need a second radio, or one receiver (an SDR) feeding the host decoder while ours sends into a dummy load. Which? Recommend an SDR now, a second radio later. If you say nothing: jobs 4-7 stop at host tests.
2. Should keys be exportable to the app for backup? Recommend no: re-enter the passphrase. If you say nothing: write-only.
3. Build Stock order hopping, which works with stock radios, keyless? Recommend only if you have a stock radio to hop with, since stock hopping on air isn't confirmed. If you say nothing: it stays last.

Out of date now: `docs/coverage.md` row "security" ("open design to be written") and roadmap 42-43 could point to the design (coordinator's call).

Next: the coordinator reviews the design; then brief job 1 (crypt-core).
