# arq-host: our ARQ on the host, first part (ARQ design job 4)

Branch `arq-host` (from `datac-fit` 1b2c0f9). Written 3 Dec 2026 UTC.

## API (`firmware/arq/arq.h`)
Pure C, no allocation, no clock: `arq_init(cfg)`, `arq_queue(kind, id, name, body, len)`, `arq_call(target, now)`, `arq_rx(now, mode, bytes, snr)` per decoded frame, `arq_poll(now, &over, &next)` hands back the over to key now (1-4 frames, one mode) and when to poll again, `arq_busy(now, busy)`, `arq_send_anyway`, `arq_events`. Frames: `arq_encode`, `arq_decode`, descriptor pack/unpack.

## Frame types
OPEN, OPEN_ACK, DATA (flags last, burst end), ACK (flag "I have data"), CLOSE (flag "your turn"), CLOSE_ACK, ID, BEACON; 15 held for adapters and refused, as are 0 and 9-14.

## Done
1. Frames and the session, 50f4f60: `test_arq` 95 checks (every type round trip, 49 bad frames and descriptors refused, a session opened, a 700 B chat carried and closed, a call to another station lost after 5 tries, the idle timeout at 60 s).
2. Two stations on a simulated channel, e20ea51: `test_arqsim` 66 checks (4 KB at 0, 10, 30 and 60 % loss, lost ACKs, a cut message resumed, turns both ways in one session, steps down in a fade and up after). Its first run caught the receiver answering before a burst's last frame had cleared LDPC: the burst-end wait is now a frame and 3 s (was a frame and 1 s).

## Choices written into `docs/arq-design.md` §2
Units of 24 B for the sequence; the ACK's bitmap step byte; DATA's burst-end flag; OPEN_ACK's steps; 3 s for LDPC in the ACK wait; MPP floors; idle counts frames sent. Listed in §2 "Choices made in job 4".

## Next
Item 3: Crypt (cryptdata version 3), the ID timer, the busy hook.
