# cat-kiss-model: which byte on the USB port belongs to whom

29 Dec 2026, on master 2fa71e661. The stock's CAT (its text command 0x08 too), the FT-817's CAT, KISS and our own link share one stream of bytes on USB. This writes down who gets which byte today, where two places decide differently, a plan with one place that decides, and what was done now.

## 1. The rules on master 2fa71e661
Session: a HELLO was taken and no BYE since. Whole: at the end of a frame or command. "Main loop" and "arrival" say when the choice is made.

| What came before | The byte or packet | Time | Whose | Decided in, when |
|---|---|---|---|---|
| Nothing open | C3 5A, or a C3 the packet ends on | | our link | `oproto_link_wants`, arrival |
| Nothing open | C0, unless five bytes ending BB or BC (an FT-817 EEPROM command) | | KISS | `kiss_port_wants`, arrival |
| Nothing open | A5 A5, or a lone A5 where a command would start | | the stock's CAT | `stock_first`, arrival |
| Nothing open | anything else | | the FT-817's CAT | `cat_take`, arrival |
| A stock frame not yet read by the main loop | any packet, whatever it starts with | until the main loop has read it, or 500 ms of quiet | the stock's CAT | `pmr_open`, main loop |
| Whole CAT commands in one packet | C3 5A or C0 where the next would start | | our link or KISS | `Pmr171Cat_LinkAt`, arrival |
| A frame of ours open | every byte up to its length | 500 ms | our link | the decoder, main loop |
| A frame of ours whole, no session | the rest of the packet | | judged as a new packet; an FT-817 key-up in it is dropped | `usbq_pass`, `ft817_no_key`, main loop |
| A KISS frame open | every byte up to a C0 | 500 ms | KISS | `kiss_port_take`, main loop |
| A KISS frame whole | the next byte in the same packet, not C3 | | KISS, up to the next C0 | `opq_link`, main loop |
| A KISS frame whole at the end of a 64-byte packet | the next packet | 500 ms | KISS if a C0 is in it (or it is full), but for whole commands of 5, 10 or 15 bytes up to that C0 with no key-up, or a key-up's end | `kiss_goes_on`, main loop or arrival |
| A KISS frame whole at the end of a shorter packet | the next packet | | judged as a new packet | `opq_wants` |
| A session | every byte | until BYE, DTR falling or 5 s with no whole frame | our link or KISS; the CAT gets none | `usbq_put`, arrival |
| Anything queued | every packet | until the queue is empty | queued, judged in its turn | `usbq_pass`, main loop |
| Any of these, queued | a CAT key-up's end | | acted on at once, and again in its turn | `usbq_stop_feed`, the pass after arrival |

A text by 0x08 is a stock frame of up to 110 bytes, so its length runs over a packet's end.

**Where two places decide differently**
- **The end of a stock frame.** `Pmr171Cat_LinkAt` counts it by the frame's length. `pmr_open` waits until the main loop has read it. The reader of stops doesn't count it at all. So a KISS frame that comes before the main loop has read the stock frame goes to the stock's CAT, and its last packets, once the main loop has caught up, to the FT-817's. This is the first fault left on master.
- **What a full packet is.** `kiss_edge` and the reader of stops ask whether 64 bytes came. Behind a CAT command in the same packet only the rest was queued, so they see a short one. This is the second fault.
- **The bytes behind a shared C0.** `opq_link` gives them to KISS, `kiss_goes_on` to KISS or the CAT, and the reader of stops looks at them as both.
- **Where an FT-817 command starts.** `Pmr171Cat_LinkAt` counts from the driver's buffer, which the serial port and Bluetooth fill too. The reader of stops counts for itself, and drops a cut command after 300 ms, as the driver does.
- **A stock frame inside the queue.** The reader of stops takes a C0 or C3 5A in its data for the start of a frame.

## 2. A plan with one decision
One function in the USB interrupt takes each packet, with its true length and time, before anything else sees it. It keeps one state: nothing, in a frame of ours (bytes to come), in a stock frame (bytes to come), in a KISS frame, in an FT-817 command (bytes to come), behind a C0 that may be shared. It gives each byte one owner: link, KISS, stock, FT-817. Everything goes through one queue with that owner beside each byte. The main loop only hands bytes on, and drops the CAT's in a session. A key-up's end is found by the same function, from the same state. `kiss_edge`, `kiss_goes_on`, `Pmr171Cat_LinkAt`, `stock_first`, `pmr_open`, `ft817_no_key`, `note_ft_off`, the queue's judging of packets and the second reader (`framed`) would go.

What it must still get right (the reviews of #489, #496 and #501):
- each program's bytes alone, twice, joined in one write, cut in two at any byte, and in blocks of any size;
- KISS frames with a C0 at each end, and sharing one, also where it is the 64th byte of a packet;
- a CAT command before, between and behind frames; a stock frame longer than a packet, with a frame behind it;
- data that holds C0, C3 5A, A5, zeros, 08 and 88: it never keys; a call sign's D (88) never ends an over;
- a CAT key-up's end is heard in the pass after it came, in a session too, behind a full queue, a cut stock frame or an open KISS frame;
- a frequency or mode change is done before the frame behind it goes out;
- DTR falling, the cable, a new USB set-up, a full queue, and a wait for room, each at its own place in the stream; the FT-817 EEPROM commands that start with C0, and a serial port's or Bluetooth's cut command beside USB's.

**What no rule can know.** Behind a shared C0 the next bytes may be a frame's data or CAT commands: `00` starts both. A rule at arrival has the same bytes to go by, so most of what the reviews still count there would stay.

## 3. The choice: the two faults alone, not the whole plan
- The plan is right, but not shown to be safer, and it can't be by 31 Dec. It would replace every road a key-up's end takes, on all four kinds of traffic, at once. It wasn't built, so its size is not known.
- The two mends are its first two steps: the end of a stock frame, and a packet's true length, are now each decided once, at arrival. With them the mixed runs lose no stop, and data asks for far fewer key-ups (below).
- What the plan would still add most: one reader of stops that sees every byte. Most of that can be had alone, in a few lines (Open 1).

## 4. What was done (4f21f666c, tests c04c00ab9)
- **A stock frame ends by its own length.** `stock_count` counts the bytes as they go to the stock's CAT, with the parser's own limits. Straight behind a whole frame, C3 5A or a C0 is our link's or KISS's, read or not. `opq_hold` keeps it waiting until the main loop has read what came before, so a frequency change still comes first. `Pmr171Cat_LinkAt` uses the same count, so a frame joined behind a long CW text is found too. Anything else behind an unread stock frame goes to the stock's CAT, as before.
- **A packet with a frame joined behind CAT commands is queued whole**, and the drain gives the CAT its part. The second way of splitting it, in the interrupt, is gone, so a full packet is known as one.

The reviews' random runs, the same bytes for both, code 4f21f666c. "Asked" is a key-up asked by data:

| Runs | master | now |
|---|---|---|
| Mixed programs, a CAT stop last: not heard, of 60,000 (keyed before it in about 53,900) | 62 | 0 |
| Link, KISS and stock programs, whole writes: asked, of 12,000 / with an FT-817 program too | 2,938 / 2,215 | 3 / 0 |
| Link, KISS and stock, joined writes | 4,617 | 183 |
| Link, KISS and stock, writes cut in two | 3,059 | 1 |
| Stock stop, everything in blocks of 1 to 200 bytes, own / shared C0s: lost, of about 1,480 | 54 / 75 | 7 / 24 |
| FT-817 stop with four zeros, the same | 3 / 48 | 3 / 48 |
| Frequency and mode changes lost, false stops, call signs taken for a stop | | the same in every sort |

- Of the sorts run, two are higher. *Frames of many zeros, cut in two, shared C0s:* 507 of 8,000 asked (master 508), 203 left keyed (200). No run asks that didn't on master; which of the data's own stops comes last differs both ways. *DTR falling and the cable pulled:* 12 and 281 of 3,000 left (10 and 275). All are the link's own overs, which that model never ends (review 6 of #489); 1,243 runs had a session, not 1,187, as fewer HELLOs are lost.
- New cases in `test_usbrx_glue`: 3 KISS frames behind a stock frame not read yet, two of them, a CW text longer than a packet, one behind a cut frame; joined or not; own or shared C0s; 200 lengths each; then a stop. And a CAT command and frames that fill a packet. On master's code the 16 of these run there failed, with up to 200 of 200 key-ups asked. On the branch all pass. Seven guards undone in a copy, each fails `test_usbrx_glue`.

Tests on c1ca6dad7: 32 port, CAT, KISS and PTT test programs, 0 failed; `test_usbrx_glue` 13,276 checks (13,298 with the review's mends), `test_usbq` 2,674, `test_btcat` 14,478, `test_pttend` 9,739. ARM syntax (plain, receive only, development): 16 files, 0 errors. The three changed files compiled alone: flash +160 bytes, RAM +2. **Not run:** the firmware build, the full suite, a radio. The runs' programs are in `~/.cache/tmp/cat-kiss-model/` (`head.sh`, `mut.py`).

## Open
1. **Mended after the second reader's review:** a stop inside a packet that goes straight to the FT-817's CAT is heard when that driver, five bytes by five, won't read it (one it does read is left to it, so a new over behind it stands); and a stock frame cut in two, whose rest starts with C0 or C3, is read when frames are joined behind it (before: 228 of 3,000 cut frames lost, now 0). The reader's own mix of all four programs, a stop last: 576 of about 7,800 not heard on master, 118 now. Left: a stock stop behind an FT-817 poll, cut after its first or second byte.
2. As on master: a stock frame cut short, then a KISS frame within 500 ms, is still the stock's; and the reader of stops takes a C0 or C3 5A inside a queued stock frame for a frame's start. Five bytes of a false stock header hold a frame behind them for 500 ms. On master that frame was lost.

## Next
The firmware build and the merge check. After 1.0: the plan's one queue, with whose each byte is beside it.
