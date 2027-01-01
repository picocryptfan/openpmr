# Stock network audio: the V3.7.6 wire format, and what V3.7.7's Opus mode changes

Independent static RE of two stock images (UHSDR ForQ900-H7-V6-171), contributed
from outside the project. No device run for this report; described in words, no
stock listings. Addresses are running addresses (image written at `0x08020000`);
`ts` is `0x2403e784` on V3.7.6 and `0x2403e7a0` on V3.7.7, and neither maps to the
SWD backup (V3.7.2). What carries over is the wire behaviour. Confidence: static,
read in the code, not checked on a radio. A few points are marked inferred or
"confirm on a capture" where the code doesn't settle them.

This fills in `docs/stock-firmware.md:250` ("the stock LAN carried audio by UDP
through the maker's cloud"), which is all we had on the stock's own audio format.
It is the stock vendor protocol, not our `oproto` (`docs/protocol.md`); the two
are unrelated, and `docs/reports/remote-audio.md` is our own LAN-audio plan.

## 1. The V3.7.6 frame

The radio sends audio to a PC over UDP on port 8000, one datagram a block. Each
datagram is a four-byte marker `A5 A5 A5 A5`, then a one-byte type, then a four-byte
radio id (from `ts+0x5b8`), then 192 bytes of payload: 201 bytes in all. Two types
carry media:

- `0x67` — PCM audio, 192 bytes.
- `0x68` — I/Q, 192 bytes.

The sender is `0x0806cae8` → `0x0806c0b8`, out over UDP (IP protocol 17) through
`0x0806b098` → `0x0806a6b8`. PCM goes out for every Mic/Line choice except I/Q (the
gate `0x08034296` at the PCM-send path). A PC reads audio by taking datagrams on
`:8000` and, per the V3.7.6 recipe, sends TX audio back to the radio's `:8000` from
its own `:8000` socket (lwIP filters by source IP and port; a wrong source port is
dropped).

## 2. What V3.7.7 changes

V3.7.7 reworks this enough that a V3.7.6 reader breaks. Four changes:

1. **The per-packet id is gone.** The frame is now `A5 A5 A5 A5 | type | payload`,
   with no four-byte id after the type. A PCM datagram is 197 bytes, not 201.
2. **The id moved to its own packet.** A new type `0x66` carries the four-byte radio
   id (from `ts+0x5b4`), a 9-byte datagram, sent about once every 1000 ticks — on the
   order of a second if a tick is a millisecond (inferred). The four-byte value reads
   as the radio id (inferred).
3. **A new type `0x69` carries Opus.** Its payload is one or more Opus packets, each
   written as a two-byte length (low byte first) then that many bytes, so the datagram
   is variable-length and a reader has to loop over it. The packer (`0x0803a1f4`) keeps
   adding length-and-packet pairs until its store empties or the next one won't fit, and
   sends either once about 100 ticks have passed or when the buffer is nearly a datagram
   full — so with 20 ms frames, on the order of five per datagram (inferred from the
   tick gate).
4. **Silence is suppressed.** With Opus DTX on, the radio stops sending all-zero audio
   or I/Q datagrams, so expect gaps rather than a steady stream.

Plain PCM (`0x67`) now goes out **only** when Mic/Line is DIGITAL (the V3.7.7 gate is
`0x080340a4`, against `0x08034296` on V3.7.6, which sent PCM for every choice but I/Q).

## 3. The Opus encoder

Set up at start by `0x08039f6c` (reached from main `0x08096ce8` → `0x08096028`):
48 kHz, one channel, the voice/VOIP application, 24000 bit/s, 20 ms frames (960
samples), DTX on. On failure the radio shows "Software AudioCodec init failed"
(`0x08108888`). The Opus code is the one in the UHSDR tree (`src/opus/`,
`opus_encoder.c` / `opus_decoder.c` in the strings), encode at `0x080d0a68`.

The two-byte length on `0x69` is little-endian, low byte first: it is written at
`0x08039f1a` (the low byte, then the high byte) and read back at `0x08039f10` (low
byte, then the high byte shifted up). The byte-buffer helper is `0x806f420`.

## 4. The Mic/Line setting (`ts+0x131`)

The source byte at `ts+0x131` gains a value and loses two:

| value | V3.7.6      | V3.7.7                     |
|-------|-------------|----------------------------|
| 0     | MIC         | MIC                        |
| 1     | DIGITAL     | DIGITAL                    |
| 2     | DIGITAL I/Q | DIGITAL I/Q                |
| 3     | (unnamed)   | CODEC — compressed audio   |
| 4     | LINE-L      | gone                       |
| 5     | LINE-R      | gone                       |

The upper limit drops from 6 to 3, and CAT `0x33` now clamps to 1..3 (was 1..5;
handler `0x08058a92`). The quick buttons read "Audio" / "IQ" / "Code" (were "USB" /
"SDR"), and the mode label shows "OP" while CODEC is active. Hand-mic keying forces
MIC during TX in both versions; on release V3.7.7 restores the previous choice (so
CODEC survives a key-up), where V3.7.6 restored only 1 or 2.

## 5. Sending audio into the radio

The TX path is unchanged except for the format. PCM for DIGITAL and I/Q comes in the
same way as before (receiver `0x0806c8a8` → `0x0806be5c`). Opus for TX is unpacked by
`0x0803a2dc`, only while the radio is transmitting, and fed to the TX audio by
`0x0803a394` once a short store has filled; the path is silent when the store is empty.
The recipe: set Mic/Line to DIGITAL (PCM) or CODEC (Opus) on the radio — neither is
settable over the net — key with PTT `0x07`, and send audio datagrams to `:8000`.

## 6. Where the stores are filled and drained

For anyone checking this against the image: samples are gathered by `0x0803a098`,
encoded by `0x0803a118` (calling Opus encode `0x080d0a68`), packed by `0x0803a1f4`
— which loops, adding a two-byte length and a packet at a time — and sent on a tick
gate. The TX side unpacks at `0x0803a2dc` and feeds at `0x0803a394`; the send and
receive stores reset at `0x08039f50` and `0x0803a084`.

## 7. Adapting a V3.7.6 tool

- Read 197-byte frames (type then payload); don't skip four id bytes after the type.
- Take the radio id from the `0x66` packet, not from an audio header.
- Accept `0x69`: loop over the payload — read a two-byte little-endian length, take
  that many bytes as one Opus packet, decode at 48 kHz mono 20 ms, and repeat to the end.
- Expect PCM (`0x67`) only when Mic/Line is DIGITAL.
- Tolerate silence gaps — no zero-filled datagrams.
- To send Opus TX audio, set Mic/Line to CODEC and send `0x69`-style frames.

## 8. Open

- The exact meaning of the `0x66` value (reads as the radio id).
