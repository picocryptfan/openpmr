# arq-design: report
`055dc28`: `docs/arq-design.md` (87 lines), design only. codec2's figures are quoted from memory (no network in this job) and marked for job 1 to check.
- Waveforms: codec2's DATAC4, DATAC3, DATAC1 as speed steps 0-2, DATAC13 and DATAC0 for signalling; no modem of our own. They run on the radio, which serves every link (Bluetooth has no audio) and the radio alone; no browser modem.
- RAM: the fork's codec2 is 700D-era with no data modes, and codec2's LDPC decoder would need about 590 KB for DATAC1; our int16 decoder about 100 KB, a DATAC1 session about 180 KB of the 256 KiB arena (estimates).
- ARQ: 14-byte signalling frames with both full calls at open and close, selective repeat over 32 frames, bursts of 1-4, 5 retries, steps picked by the receiver's SNR, turns in one session, resume by message id, a 3 s busy check with backoff.
- Crypt seals the message in 1 KiB ChaCha20-Poly1305 chunks (cryptdata version 3), headers and calls clear, no send without a key; Hop needs dwells of 6 s or more, else refuses. FreeDATA: an adapter later; ARDOP is the Winlink route; internet mail through Winlink first.
- First jobs: 1 `datac-host` (L, no owner), 2 `arq-host` (L, no owner), 3 `arq-glue` in the fork (M-L, a receive test and dummy-load key-ups; protocol 1.4, 0xC0-0xC5, bit 27).
- Q: a second station for job 6? Recommend a second PMR-171; nothing said: our host build on a laptop with any SSB rig as the far station.
- Q: FreeDATA on-air adapter? Recommend not before job 6; nothing said: not built.
- Q: internet mail? Recommend Winlink only, no gateway of ours; nothing said: Winlink only.
- Q: if DATAC1 misses the arena? Recommend the radio stops at DATAC3 first; nothing said: stops at DATAC3.
