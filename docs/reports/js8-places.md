# js8-places (29 Dec 2026): no JS8 speed pushes another out of the places all four share

Branch `js8-places`, from 2fa71e661. Audit item B12. Receive only; no radio in this job. Every callsign in the tests is made up.

## Which places are shared (read in the code of 2fa71e661)
| Where | Places | Shared by the speeds? |
|---|---|---|
| Frames of one slot, in the engine (`js8.h`, `JS8_MAX_DECODES`) | 30 | No: each slot is one speed's and has its own 30 |
| Messages being put together (`js8_msg.h`, `JS8_JOINS`) | 30 | Yes. With all taken, the one silent for longest by the clock went, whatever its speed. A Slow one waits 30 s between frames, so it looked the most silent |
| The list on the screen (`pmr171_js8_glue.c`, `view`) | 30 for the chosen speed, 30 for the others together | Those 30, yes: a slot was cut to the room left, to nothing when another speed had filled them |
| JS8_LIST to the app | taken from the screen's list | Yes, the same cut |
| The app's joiner (`web/js8.js`) | 30 | Yes, the radio's rule |
| Whole messages waiting for a link | 4 | Yes, in turn; each pass sends one. Not changed |
| Stations heard, heartbeats, inbox | 40, 20, 16 | Yes, by age; a station comes back with its next message. Not changed |

## What was lost on master
`test_js8 --join` (`test_join_band`): an hour of a made-up band, each slot read when it ends, its 30 strongest frames at most, the same frames given to one joiner for all speeds and to one of each speed's own. Whole messages of those its own joiner gave:

| Band | | Normal | Fast | Turbo | Slow |
|---|---|---|---|---|---|
| 40 Normal, 3 of each other, no pauses, every frame read | master | 1819 of 1930 | 190 of 297 | 488 of 497 | **1 of 87** |
| | now | 1569 | 297 | 497 | 87 |
| The same, 10 % of frames missed | master | 1293 of 1382 | 207 of 207 | 335 of 335 | **1 of 57** |
| | now | 1141 | 207 | 335 | 57 |
| The same, pauses of 0 to 4 slots | master | 1088 of 1091 | 138 of 138 | 225 of 225 | 28 of 38 |
| | now | 1081 | 138 | 225 | 38 |
| 34 Turbo, 3 of each other, no pauses, 10 % missed | master | 35 of 138 | 145 of 206 | 3265 of 3432 | 0 of 68 |
| | now | 138 | 206 | 2753 | 68 |

- **Where it starts** (`test_js8 --band`, 16 to 40 Normal): beside 3 of each other speed, Slow loses messages on master from 24 Normal stations that never pause (28 with frames missed), or 36 that pause 0 to 4 slots. With pauses of 0 to 8 slots nothing is lost up to 40.
- **Can one really meet that band?** Not known. The most messages under way at once in all we have recorded on the air (793 messages, 23 to 28 Dec, one speed at a time) is 5. So it isn't the band our antenna hears now. The mend went in because the made-up band loses nearly all of Slow, and it is small.

## The mend
- **fc0f3ee13**, the joiner, radio and app alike: each speed keeps 7 of the 30 places (`JS8_JOIN_SHARE`). With all taken, only a speed with more than 7 gives one up, its longest silent first. Four times 7 is under 30, so one speed always has more. The rest goes to whoever needs it: one speed alone still has all 30.
- The same commit: text without a name, which a false decode can give, takes no place from a message with one, even when it says it begins a message. Before, only frames that begin nothing were held back. A false decode that reads as a callsign can't be told from a real one.
- A message to us still goes last, but now of those that may go: with more than 7 of one speed, all to us, one of them goes before another speed's message to someone else.
- **3377b65f5**, the screen's list, and so the app's: each of the three speeds not chosen has 10 rows of the 30 when it needs them; the fullest one's last rows make room.
- **What it costs:** in a band past 30 messages at once the full speed loses more of its own (the table: Normal 1819 to 1569). More places would mend that too; I added none, since nothing heard so far comes near 30.

## Memory and time
- The two changed files as the firmware compiles them (one object each, not linked): flash 112 B more for `js8_msg.c`, 204 B for the glue; RAM the same. `armsyn.sh` gives no sizes. No new static variable, so nothing for `tools/devpeek-secrets.txt`.
- A new message with all places taken, on the computer: 985 to 1024 ns now, 1005 to 1161 ns on master: no longer within what two runs vary. The list is built once a slot: one more pass over its 60 rows at most, and 10 rows at most given up. The radio's own longest pass is not measured.

## Tests
- On the code of 3377b65f5, 0 failed in each: `test_js8 --join` 54264 checks, `--near` 72054, `--station` 644; `test_send_glue` 4147; `test_js8run` 125; the app's `js8*.test.js` 36 tests. ARM syntax check on af9c40ac4: 6 files, 0 errors.
- On master's code: `--join` 21 failed; `test_js8_view` failed for all four chosen speeds.
- Guards undone, on copies, each caught: the share, the rule for text without a name, the share one too small (joiner); the share, the fullest first, the last rows first (list).
- `test_js8_view` was changed: it held the old cut to the room left as right. It now asks for 10 rows a speed, and that no row goes while there is room.
- **Not run:** all of `test_js8`, the full host suite, panelsim, the firmware build, any radio.
- For the coordinator's build line: `test_js8 test_js8_all test_js8_ui test_js8run test_js8_state test_js8_compose test_send_glue test_send_glue_rx`.

## Next
The build and the merge check; then `run.py diag` on the radio for the longest pass.
