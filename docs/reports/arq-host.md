# arq-host: our ARQ on the host, first part (ARQ design job 4)

Branch `arq-host` (from `datac-fit` 1b2c0f9), 3 Dec 2026 UTC. Code: 50f4f60 (frames, session), e20ea51 (simulated channel), 228eb2f (Crypt, ID, busy). `make -s -C firmware check` passed on 4ec7bca (same code as 228eb2f).

## API (`firmware/arq/arq.h`, `arq_crypt.h`)
Pure C, no allocation, no clock. `arq_init(cfg)`; `arq_queue` / `arq_queue_sealed`; `arq_call(target, now)`; `arq_rx(now, mode, bytes, snr)` per decoded frame; `arq_poll(now, &over, &next)` hands back the over to key now (1-4 frames in one mode) and when to poll again; `arq_busy(now, busy)`, `arq_send_anyway`; `arq_events`; `arq_open_sealed(keys)`. `arq_encode` / `arq_decode`, descriptor pack and unpack. cryptdata gains version 3 (`cryptdata_v3_*`, chunk and whole message); version 2 unchanged.

## Frame types
OPEN, OPEN_ACK, DATA (flags last, burst end), ACK ("I have data"), CLOSE ("your turn"), CLOSE_ACK, ID, BEACON. 0, 9-14 and 15 (held for adapters) are refused.

## Tests (by name, on 228eb2f)
- `test_arq` 95 checks: every type round trip, 49 bad frames and descriptors refused, a session opened, a 700 B chat carried and closed, a call to nobody lost after 5 tries, the idle timeout at 60 s.
- `test_arqsim` 66 checks, under 0.01 s of PC time each: the results below, lost ACKs, a cut message resumed, turns both ways on one OPEN, steps down in a fade and up after. Its first runs found the receiver answering before a burst's last frame cleared LDPC (now it waits a frame and 3 s).
- `test_arqx` 1217 checks (most from per-poll loops): version 3 round trips (0 B to 4 KB), wrong key id and forged key refused and counted (`test_cryptdata` 157, `test_cryptlink` 44, unchanged, pass), cut, reordered, readdressed and other-session messages refused; a sealed 4 KB message through the ARQ; no key, nothing sent; the ID timer; the busy waits, the hold after 10 and the operator's press.

## Simulated (4 KB, 12 dB, LDPC delay 0-2.8 s, 2 % header corruption, half duplex; A+B)
- 0 % loss: whole, 11+6 frames, 41+6 s on air, 0.9 min, 0 retries.
- 10 %: whole, 18+12 frames, 70+14 s, 2.1 min, 7 retries.
- 30 %: whole, 17+9 frames, 60+7 s, 1.8 min, 5 retries (one seed: a lucky run, faster than 10 %'s).
- 60 %: lost in all 4 seeds (3 at the OPEN, one after 5.3 min and 27+12 frames); the message stays queued.
- Cut at 105 of 173 units, resumed: 6 frames, 20 s. A 12 KB fade (-1 dB): 5.3 min, 2 steps down, 2 up. ID at 30 s over a 10 min session: 14 each.

## Choices written into `docs/arq-design.md` §2 ("Choices made in job 4")
Sequence in 24-byte units; the ACK's bitmap-step byte; DATA's burst-end flag; OPEN_ACK's steps; call and grid coding; CRC24 and CRC32; 3 s for LDPC in the ACK wait; MPP floors; idle counts frames sent; version 3's associated data; the ID's own over; the busy hold.

## Next
- RAM: `tx_map` (8 KB) sits in `struct arq`; make it the caller's, like `rx_map`, before the radio.
- §4 row 4 named job 1's modems on simulated channels; this job used frames as bytes per the brief. A run through `datac` audio needs nothing `datac` lacks.
- The radio's memory for the ARQ's state: partial messages by sender and id (one held now), and chunk-by-chunk sealing as the app streams (`cryptdata_v3_seal_chunk` exists; `arq_queue_sealed` seals whole).
- The busy check's detector (preamble, energy) and protocol messages: job 5. Margins and the lost-frame estimate: on air, job 6.

## arq-lean (second part, 3 Dec 2026 UTC)
Branch `arq-lean` from `arq-host` 398796b. Code: 5fb2fc1 memory, e93c399 reply gap, a9942eb modem harness, 1f5068f store, e37a4b9 streamed sealing. On e37a4b9: `test_arq` 100, `test_arqsim` 102, `test_arqx` 1284, `test_arqmodem` 160 checks pass; `make -s -C firmware check` passed.
- Memory: rx_buf and both maps are the caller's: `arq_mem_bytes(n)` = n + 2 x ((n / 24 + 10) / 8), 1036 B for 1 KB, 4140 B for 4 KB, 16556 B for 16 KB; `struct arq` is 504 B (printed by `test_arq`). A message past `tx_cap` is refused.
- Over the modems (`make -C firmware arqmodem`, 11 s PC): each frame through `datac` in the over's mode, white noise at the SNR in 3 kHz, 100 ms TX/RX turnaround each way; a 1 KB chat:
  - 0 dB (codec2 heard -0.6 dB): DATAC4 throughout, 25+11 frames, 0 retries, 128+24 s on air, 2.8 min, PC 6.1 s.
  - 12 dB (heard 8.3 dB): DATAC1 from the OPEN_ACK, 5+4 frames, 0 retries, 16+4 s on air, 0.4 min, PC 1.3 s.
  - 0 dB rising to 15 dB at 20 s: 2 steps up, 15+9 frames, 0 retries, 59+18 s on air, 1.5 min, PC 3.7 s.
  - Without the gap the message was lost at both SNRs: the receiver keyed on the decoded frame, inside the sender's postamble and turnaround.
- Held messages: `cfg.store`, `store_n` slots of `struct arq_held`, each with the caller's rx_cap buffer and map (0 slots keeps the one-message path). Test, store of 2, 12 KB each: three resumes took 14 frames each, the evicted message 27 from the start. Found on the way: `arq_init(a, &a->c)` wiped its own settings; fixed in 1f5068f.
- Streamed sealing: `arq_seal_begin`, `arq_seal_feed`, `arq_queue_streamed` hold one 1 KiB plain chunk at most; the bytes match `cryptdata_v3_seal` for 0 B to 4 KB, and a 3000 B message fed in 600 B pieces opens the same at the far end.
- Written into §2: the 500 ms reply gap; the store's order (free, whole, least recently resumed); streaming holds one chunk.
- Next: `datac` sends one frame a burst (a 4-frame over carries 4 preambles), has no mode finder (the harness demodulates the over's mode; the radio must listen in the signalling and data modes at once) and no busy flag. codec2's SNR reads 3-4 dB under the set SNR at 12 dB: the step margins, job 6. Job 5: the busy detector, protocol messages, the app taking a message from `rx_buf` (the slot's with a store).

## data-busy (third part, 3 Dec 2026 UTC)
Branch `data-busy` from master 67586eb. Code: d326166 busy detector, 21e0c0f finder, 22eb1e3 harness, b89a029 F9, 8a87e65 F12.
- Busy detector (`firmware/datac/busy.{c,h}`, d326166): busy when the 300-3000 Hz energy of a 250 ms window is over the floor plus 6 dB (setting), or the caller's "preamble heard" (`datac_rx_synced`) on the block; busy holds 500 ms after either. Floor: the least window energy of the last minute, kept a second at a time, so it falls at once and follows a rise a minute late. State 368 B, the caller's; 7.6 us a 20 ms block on the PC. `test_busy` (16 checks): 70 s of noise clear after 2 s, DATAC4's receiver never synced on it; SSB-like and CW at +6 dB in 3 kHz busy 100 % of blocks, CW at 0 dB never; a DATAC4 burst at -5 dB busy in all 48 blocks with energy never over (and decoded); a 10 dB rise over 60 s busy 27 s of it and 26 s after, then clear.
- Mode finder (`datac.h` `datac_find_open/feed/next/synced`, 21e0c0f): opened with a mode set, fed up to 2000 samples, gives each frame heard with its mode; `synced` is the busy detector's preamble input. Host inside: a receiver a mode, each with its own buffer; while one is synced the others pause. Job 3 swaps the inside (one front end, a shared search) under the same calls. `test_busy`: a burst in each mode at 10 dB found in its mode (one CRC-bad decode by another mode); 0.64 s PC a second of audio, nearly all the searches. Pausing on trial too cut the harness to 66 s but lost a burst there and failed the rising case, so the pause waits for sync.
- Harness (22eb1e3): each station hears 50 ms at a time, noise between overs too; the finder of all five modes runs from 50 ms before an over to 200 ms after; the busy detector always, alone feeding `arq_busy`; 65 s of noise before the call. Beside arq-lean (on 22eb1e3): 0 dB 25+11 frames, 0 retries, 128+24 s air, 2.8 min, all as before, PC 39.7 s (6.1); 12 dB 5+4, 0, 16+4 s, 0.4 min as before, PC 8.9 s (1.3); 0 to 15 dB 21+14 frames (15+9), 2 retries (0), 93+31 s air (59+18), 2.5 min (1.5), top DATAC3 not DATAC1, so its check fails, with 3 CRC bad and 2 collisions (cause not traced; a guess: another mode's receiver synced on an over and paused the right one). No busy waits. PC 91 s in all, 66.5 s in the final run, over the brief's 60 s either way. Master's `arqmodem` rule lacked ldpc16.c and did not link; fixed in 21e0c0f.
- F9 (b89a029): `struct arq_held` gains `handed`, which the app sets once it has taken a message; a new message takes a free slot, else a handed-over one, else the least recently resumed, whole or partial. `arq_open_sealed(a, slot, ...)` opens a held slot (NULL: the current message). `test_arqx` held_sealed: in a store of 2, a sealed message waiting for its key outlives two new ones, then opens. `test_arqsim` held: its app now marks each message it takes as handed over, since the old rule let whole ones go first; its assertions are unchanged.
- F12 (8a87e65): CLOSE_ACK's result gains 3, "refused"; the frames' other fields and cryptdata version 2 stay as they were. The receiver sends it and ends refused; the sender ends refused and drops the message. `test_arqx` refused: 4 KB to a 1 KB receiver, both ends refused after 13.4 s and 2 frames. Neither new test was run on the code before its fix; by the code they fail there (whole slots went first; the sender ended lost).
- Written into §2 (line 75 and the one after it): the store's order with the handed-over flag, and the refusal.
- Checks on 407056d: `make -s check` passed; `test_arq` 122, `test_arqsim` 102, `test_arqx` 1347, `test_cryptdata` 158, `test_busy` 550, `test_datac` 80 pass; `test_arqmodem` 1 of 6362 failed (the rising case's step), PC 66.5 s this run. Before, on 67586eb: `test_arq` 122 and `test_arqsim` 102 pass; `test_arqx` and `test_cryptdata` did not build from the archive (no submodules), and `arqmodem` did not link.
- Next: the finder's PC (91 s, over 60 s) and the rising case's failing check (trace its CRC-bad frames and collisions); one frame a burst (codec2's preamble and postamble calls for a several-frame over); job 5's glue (the busy detector and the finder on the radio's receive, protocol messages). Left: an idle receiver answers a refused message's repeated CLOSE again, not its repeated DATA.
