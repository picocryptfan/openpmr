# cat-cwtext: CW text by CAT 0x08, and a CW key-up by a CAT program that is gone

Branch `cat-cwtext`, from master at 2ed3b7d9f, 29 Dec 2026. No radio, nothing keyed: host tests and reading only. The stock's side is in `cat-b9.md` (part 2) and `cat-ptt-cwtext.md`. The transmit review of c3b0977d8 is taken in. Waits for the merge check, then the owner's sitting (T3c in `docs/test-plan-usb.md`).

## What it does
- 0x08 sets the keyer speed as before. Text behind the speed (1 to 101 characters) is sent once, whole, by the radio's own CW text sender, so by `RadioManagement_Request_TxOn` and every check of a key-up. The answer is the frame's echo, as the stock's, refused or not.
- **Rules:** those of CAT's PTT: TX lock, TX policy, TX timer, Watt and SWR protection. Not under "USB control" (the coordinator's decision). From Bluetooth it needs the owner's yes on the radio, as every CAT command that sets something.
- **Refused whole**, never kept for later: out of CW; a character with no Morse code; spaces alone; Crypt on; while anything sends, is keyed or asked for, a second 0x08 included; while a scan runs, since a key-up stops it on a channel and mode that may not be the text's; over 1 s old, or with the port closed behind it. The TX policy's refusal and a late one are said on the screen. The others are silent, since a refusal's note ends a send under way.
- **Ends:** by itself at its last character; at once by any program's TX off (0x07 with 1, the FT-817 set's PTT off, the app's, RTS), the cable, Bluetooth's end, the link session's silence, DTR falling, the PTT or a key, an app's Stop, Crypt, a mode change, a trip.
- A HELLO is refused while it sends (`Pmr171Cat_KeyedOn`).

## Where it differs from the plan in `cat-b9.md`
- The plan had owner -1 (A-CALL's) and a flag in the CAT glue, with `cwtext.c` and its glue unchanged. A flag can outlive its text and then end someone else's, so the text has an owner of its own, `PMR171_CWT_CAT` (-2), in `pmr171_cwtext_glue.c`. Crypt then stops it by the sender's own rule, and an app or A-CALL can't add to it.
- The stops are in one place, `Pmr171PttStop_ProgramOff`, which every program's TX off already calls.

## Where it differs from the stock
- One frame sends its text and ends. The stock takes one step a frame and leaves the key down.
- The speed is words a minute, as our keyer's. The stock's is a tick count.
- Any keyer mode will do. The stock wants KEY.

## A CAT program killed while keyed in CW
In CW, DTR is the key while CAT's PTT is on, so one fall can't end the key-up: it ends an element. New rule, both CAT paths, USB only: a fall after the key-up, DTR low since, and no CAT byte, for 15 s (`PMR171_CAT_IDLE_CW_MS`) ends it. In CW text DTR isn't the key, so a fall ends it at once. It was 5 s until the review: fldigi with RigCAT keys by DTR, asks the radio nothing while it transmits and holds its PTT while it waits for typing (its source, read 29 Dec 2026). The cost: such a program that pauses over 15 s loses that PTT, and what is typed next isn't sent. With RTS as the PTT, the RTS rule holds as before.

| The program is killed, or hangs | CAT PTT in CW | CW text |
|---|---|---|
| DTR falls (the port closed with HUPCL on) | 15 s; no carrier meanwhile, the key is up | at once |
| DTR stays up (Hamlib on Linux) | the key is down, so a carrier: the TX timer, 60 s by default. With the timer longer or off: 120 s after the last CAT byte, if one came 10 s or more into the key-up | its own end, or the TX timer if that comes first |
| the same, timer off, no byte after the first 10 s | nothing in this code ends it but the cable, an unkey or a protection | its own end |

- Longest text: 101 zeros, 22 units each, so 533 s at 5 words a minute, 133 s at 20, 56 s at 48. With the timer at 60 s a long text at an ordinary speed is cut off by it, and the rest is thrown away.
- `printf ... > /dev/ttyACM0` closes the port behind the text: with HUPCL on, that ends it. A script must hold the port open.
- A program that opens the port within those 15 s raises DTR over the old PTT, which is a carrier until it lowers DTR or unkeys. Before, that held for as long as the PTT did.

## Tests
- `test_cat`: every length from 0 to 101 handed over once, 102 no frame; Bluetooth before the owner's yes; a frame cut at every byte, one wrong byte anywhere, 2,000,000 bytes of noise: nothing. Noise heavy in syncs did hand a text over: a frame has a 16-bit CRC and nothing more, as a PTT on has.
- `test_catptt_glue`: each refusal; each end on USB, Bluetooth and the serial port; the CW rule on both paths, with DTR up again, one element, a poll (in the very pass that would end it too), DTR low all along and a PTT on since; a pause of 14 s keeps the PTT, 15 s ends it.
- `test_cwtext_glue`: alone in the sender, ends by itself, never again after a stop, one in an interrupt right behind the hand-over or just before the key-up included, the stop ends no one else's.
- `test_usbrx_glue`: a whole 0x08 frame inside KISS frames, and as a link frame's text with the write cut at every place, in a session and out: nothing sent.
- 34 broken copies, one guard gone in each: all 34 caught. After the review, two more (the owner set with its text, the scan): both caught.
- The review's random run on 097510ddb: 6,000 runs, 21,684 texts taken, 84,857 stops: no carrier without a text of its own, none sent twice, none left on. The key-up's and the break's lengths in it are models.
- The changed firmware files compile (syntax only) for the TX and receive-only images, no warnings. No full build, no full host suite: the merge check's.

## Next
The merge check with the firmware builds, then T3c with the owner there.
