# encoder-2: a tuning knob that never hops back

Job encoder-2, 30 Nov 2026. Branch `encoder-2` in both repositories.

## The decoder
`firmware/keys` `keys_quad_feed` (replaces `keys_quad_edge`): the state is AB, rest 11 at
position 0 of the cycle 11, 01, 00, 10 (A falls first). Each read takes the difference of
positions mod 4: 0 nothing, 2 (a two-bit jump, a missed state) ignored, 1 or 3 a step of
+1 or -1. On reaching rest it gives +-1 only if the walk is +-4, then starts from 0, so
bounces between neighbours cancel and a turn back before rest gives nothing. Started away
from rest, the first return to rest only syncs. `sign` turns the count.

## The feed, and why
A 1 kHz poll from SysTick (`SysTick_Handler`, already running for HAL's tick), both pins
from one read of GPIOD's IDR, in `Pmr171Keys_EncoderEdge` (name kept: it is the pin check's
ENC_READ). Why not EXTI on PD4 and PD5: line 5 shares the EXTI9_5 vector, needs a stock
set-up check and a pin allow-list change, and a bouncing contact can fire the interrupt
thousands of times; the poll costs a fixed 1 kHz, never sees most bounce under 1 ms, and a
state lasts 2.5 ms even at 10 ms a detent. EXTI 4 stays set up as the stock has it (the pin
check wants it) but its NVIC line is no longer enabled, so the decoder has one writer.
No pin allow-list change.

## What UHSDR gets
`UiDriverEncoderRead` (H7 path, `drivers/ui/encoder/ui_rotary.c`) skips changes under
USE_DETENTED_VALUE (4), as from a x4 quadrature timer with one cycle a detent. The glue adds
4 to its running count per detent (wrapping at ENCODER_RANGE), so each detent is one tuning
step; `Pmr171Tune_Step` takes only the sign, `enc_speed` the size, as UHSDR's own timer gives.

## Direction: a conflict to settle on the device
The brief says clockwise is A-first and the stock counts +2 a detent clockwise up. In the
record the first five detents are B-first (11, 10, 00, 01, 11) and the runner's model of
the stock rule (+1 when A equals B) counts them +2; the record has no label, so both can't
hold unless the first five were counter-clockwise. The glue keeps the merged code's way,
B-first up (ENC_SIGN -1 with the decoder's A-first positive). One `watch --set encoder`
with the turn direction noted settles it; flipping is ENC_SIGN alone.

## Tests (`firmware/test/test_keys.c` test_quad, rewritten: the old one fed A edges only)
Each waveform runs through a 1 kHz poll at two phases, a 2 kHz poll and an edge feed:
clean cycles at 15-37 ms a state each way; 1, 2, 5, 10, 20 bounces of 5 us to 2 ms on A,
B or both, each way; reversal 1-3 states in, and at rest; a missed state at each of three
places (that detent lost, the next four counted); 200 detents at 10 ms each way; 1-3
states back right after each detent, never a wrong step; sign -1 and start away from rest.
Runner: `watch --set encoder` defaults to `--min-ms` 10 and prints `detents A-first N
B-first N` next to the stock count; test_watch_encoder_counts gained two asserts and
test_watch_encoder_reversals_and_short_detents is new.

## Checks
- `make -C firmware check test`: exit 0 on 457b491 (pmr171-open-source).
- `pytest -q tools/swd`: 108 passed (content of 457b491, run just before that commit).
- `firmware-pmr171` rc=0, warnings 37, flash guard 59/0; `firmware-pmr171-negtest` rc=0,
  warnings 37, pins negative test ok; both on fork c7d797d1 with 457b491.

## Next
Device: one labelled `watch --set encoder` (a few detents clockwise, then back) to set the
direction, then a flashed-build check of the knob (needs the owner's OK for the flash).
