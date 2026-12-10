# rx-trials-1: the decoders on air, receive only

Brief: `docs/briefs/rx-trials-1.md`. Radio on store-16's build, TX lock on, link `/dev/ttyACM0`. No key-up, no flash or SWD write.

## The runner
`tools/rx-trial.py`: per row it tunes (STATE_SET RX Hz and mode only), turns one decoder on (FT8_CTL, JS8_CTL with JS8_TABLE, or the DECODER setting by SET_VALUE), sends FT8_CLOCK from the PC's UTC for the slot decoders, collects pushes, then undoes each step and sends BYE. Every outgoing frame is checked on its bytes against an allowlist (`check_out`): HELLO, BYE, PING, PONG, CONTROL, STATE_GET, STATE_SET (RX Hz, mode, filter only), SUBSCRIBE (no audio), MENU_READ, SET_GET, SET_DESC, SET_VALUE (the DECODER item only), FT8_CTL (0-2), FT8_CLOCK, JS8_CTL, JS8_TABLE. Raw logs stay in the job's scratch.
Host tests: `pmr171/tests/test_rx_trial.py`, 45 passed (26 refused frames: PTT, FT8_SEND, JS8_SEND, TEXT_SEND, PACKET, KEY, SET_STEP, AUDIO, stock CAT 0x07 and tune, TX Hz and power in STATE_SET, others).

## Rows
(in progress)

## Next
Run the rows in the brief's order: menu, FT8 40 m.
