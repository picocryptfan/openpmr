# CAT 0x07 and 0x08 in V3.7.6: 0x07 keys, 0x08 sends CW text

An earlier version of this report read the V3.7.6 CAT path as if `ts+0x517`
held the frame's command byte. It does not. A hand-off routine turns the
command into a handler number first, and only that number reaches `ts+0x517`
and the dispatcher. With that layer in place, 0x07 is still the PTT key, as in
V3.7.2 and in `firmware/cat`; the CW-text sender this report traced is reached
by 0x08, not 0x07.

Everything below is static V3.7.6 (image base 0x08020000), read against the
hand-off routine and the handlers' own replies; none of it was tried on a
radio.

## The hand-off: command to handler number (0x08095ecc)

0x08095ecc takes the frame's command byte and, for commands 0x01 through 0x08,
reads a small branch table at 0x08095ed8 to pick a handler number, which it
stores in `ts+0x517`. Commands outside that range store their own value.
Several commands split on their first data byte:

| Command | First data byte | Handler in `ts+0x517` |
|---|---|---|
| 0x01 | 1 | 2 |
| 0x02 | 0 / 1 / 2 | 3 / 4 / 5 |
| 0x05 | 1 | 6 |
| 0x07 | 0 / 1 | 0 / 1 |
| 0x08 | keyer speed (held to 5-48, kept at `ts+0x11b`) | 7 |

The dispatcher at 0x08058380 then reads `ts+0x517`, bounds it to 0x00-0x67 and
jumps through a halfword table at 0x080583a6; an out-of-range or unset number
(the routine parks 0x69 when it refuses) lands on the shared echo/no-op at
0x08059368. So the value in `ts+0x517` is a handler index, not the CAT opcode.

## 0x07 is the key/unkey pair (handlers 0 and 1)

- 0x07 with first data byte 0 reaches handler 0 and the TX-on routine at
  0x08095bec, which gates on the TX-enable flag (`ts+0x1e1`, bit 3) and starts
  the switch to transmit. Its reply carries `07 00`.
- 0x07 with first data byte 1 reaches handler 1 and the TX-off routine at
  0x08095c54, unless the FM-broadcast state `ts+0x64` is 1, in which case it
  toggles the FM radio instead. Its reply carries `07 01`.

The `07` the replies echo is the command itself, which is why this is PTT, the
same as V3.7.2 and as `firmware/cat`'s `remap()`: 0x07, d0 0 = key, d0 1 =
unkey.

## 0x08 feeds the CW-text sender (handler 7)

0x08 stores handler 7 and keeps its first data byte as the keyer speed, held to
5-48, at `ts+0x11b`. Handler 7's slot (0x08058512) tail-calls the CW-text
sender at 0x08053a24:

- It checks a busy byte (`ts+0x5d`) and the mode byte (`ts+0xb3`). Outside CW
  mode (mode is not 2) it clears its 0x80-byte buffer, parks the 0x69 refusal
  marker and returns, so nothing is sent.
- In CW mode it also wants the keyer set to KEY (`ts+0x11a` is 2); otherwise it
  bails the same way.
- With CW and KEY it walks the frame payload (length at `ts+0x518`, text bytes
  after the speed) and takes each byte up to 0x7a as ASCII to send.

`firmware/cat` already reads 0x08's first byte as the keyer speed; the text
payload after it is the part these notes did not have.

## Not inert: 0x02 and 0x08

An earlier version called 0x02 and 0x08 inert. That was the same handler-number
confusion: the 2 and 8 in the table above are handler numbers, not the commands
0x02 and 0x08. Command 0x02 runs handlers 3 to 5 by its first data byte, and
0x08 runs handler 7.

## Receive-only note

0x08 can put the radio into transmit, because the CW-text sender keys CW. A
receive-only precaution that lists 0x07 should list 0x08 as well.
