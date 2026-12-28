# clk-start: the clock chip's start writes and checks every register it relies on (28 Dec 2026)

Branch `clk-start`, #470, from master 10426a874. Code: b6a2f2a0b, then 14bf7268f after the TX review; tests c398f8289. Tested on a
computer only: no radio, no firmware build of either yet. Replaces #394, whose read-back can't pass on the radio.

## Before it merges: a receive-only run on a radio
The way it reads was worked out from one radio's records and has never run on one. Wanted, `run.py diag` after each: a restart, a restart
after a broadcast FM listen, and a cold power-on (the owner's hand on POWER).
- A pass: `clock chip: confirmed; 0 tried again, 0 not acknowledged; 0 later rounds`, PLL A and PLL B locked, 149 spread spectrum not seen on.
- "not checked" is no proof of a fault and TX works, but the way it reads doesn't hold there: note the bits and the register it names.
- S-meter and noise floor on several bands against `master`'s image, same antenna: the status read sends the FM chip 0xFF as well.
## 1. Reading past the FM chip
- The FM broadcast chip answers at the clock chip's address, 0x60, and both drive the data line: a read is the AND of the two.
- The record of 23 Dec (`raw-151517.bin`, 64 long reads after our start): byte 0 is ANDed with the register number sent, byte 1 with the first
  value byte of the last write (0xFC in the second copy), bytes 2 to 5 are nearly always 0, and from byte 6 on the FM chip sends 0x58, 0x04 over and over.
- So the start writes 0xFF to register 3 (all outputs off, as the stock's start does) and reads each register as byte 1.
- A 1 in a read is always the clock chip's own. A 0 is only when the FM chip has let that bit go. An acknowledge proves nothing.
## 2. What it writes
| Register | Value | Why |
|---|---|---|
| 9, 15, 24, 165-167 | 0x00 | AN619's reset values (Rev. 0.6) |
| 22, 23 | 0x80 | AN619 prints 0x00; the radio's chip read 0x80. Bit 7 powers down outputs this part hasn't got, bit 6, the one we rely on, is 0 either way |
| 149 | bit 7 cleared, only when it reads 1 | spread spectrum on PLL A, which only a key-up uses; read again, refused if it stays |
| 2, 183, 187 | not written | 2: reserved bits, read 0x02. 183: the crystal's load, a change moves every frequency. 187: no printed value. 183 and 187 are shown in `diag` |

Then the receive state, both PLLs reset, outputs on. Three tries a row; tries 2 and 3 wait 5 ms between the 0xFF and the read.
## 3. The rule: refuse on proof or silence, warn when a bit can't be seen
A row still not right after its tries is judged at the end, every register again after one 0xFF. The first sweep gathers the bits that
show as 1 anywhere: from then on a 0 there is the clock chip's. What the second finds wrong counts once a third finds the same row wrong.

| Result | When | TX | Start-up screen | Rounds |
|---|---|---|---|---|
| confirmed | every row read back right | yes | ok | none |
| not checked | a 1 that belongs there never shows, nothing else wrong | yes | "not checked", not red | none |
| wrong | a 1 where a 0 belongs, or a 0 in a bit that shows elsewhere | no | "check failed", red | 10, 2 s apart |
| silent | a write or read not acknowledged in its three tries, or no chip found | no | "check failed" or "not found", red | 10 |
- A value proven wrong and then hidden in a later round stays refused until those bits show again (my choice, on the safe side).
- A refused PTT says "TX off: clock chip check failed", code 82 of its own: `txrefuse`, `protocol.md`, the app, `usbctl`, the manual.
  The library passes the number on and has no list of words; Hamlib's docs in this repository list no refusal codes.
- The status is read 21 ms or more after the last PLL reset, in receive. `diag` shows the switch-on's own failure beside the latest round.
- Rounds run only in receive, no PTT asked, FM radio closed. Waits never block the main loop: the pass ends and a later one goes on.
- **Time**, counted on the real `softi2c.c` at 5 us a half bit: a good start 34.4 ms (29.4 before; the 5 ms wait before 149 is new), all bits
  hidden 124 ms, the longest tried 135 ms, no chip at all 150 ms. A step 0.93 ms at most, 8 steps 4.66 ms. Interrupts come on top.
## 4. Tests
- `test_clkbus`, new: the review's bit-level model of both chips. A good chip, the FM chip 50 us to 12 ms late, 240 delays, twice (a late value dropped
  or still coming): 480 of 480 confirmed. Every set of held bits: 1 confirmed, 255 not checked, 0 refused.
- `test_clkregs`, 14,766 checks: 248 stuck bits (the review's 247 and 149 bit 7), all refused. That counts on register 3 showing its bits 3 to 7,
  not known of the radio's chip: without them 53 bit 4 (CLK1, off in TX) is a warning, the other 244 outside register 3 still refused. Also any
  one read blank on a good chip: never refused; two rows wrong, one of them hidden: the other found.
- `test_osc_own`: rounds, the 20 ms, the waits, hidden after wrong, the first failure kept, and **`ui_driver.c`'s own call, cut out and
  run** over receive, PTT and FM radio.
- Broken copies: 21 of 21 caught, each by a test that ran and failed, the three of that call among them.
- At c398f8289: `test_clkregs`, `clkbus`, `osc_own`, `txrefuse`, `txchain`, `txrefuse_glue`, `refusal_send`, `spur`, `txrxswitch`, `si5351`, `rfp_startup`: 0
  failures. `test_run.py` diag rows 41 passed, `test_usbctl.py` refusal words 4, web 961. ARM syntax: 26 files, 0 errors.
- Not tested: a lost PLL reset (177 clears itself), and an FM chip that lets go of different bits at random from read to read, which could
  have a good chip called wrong.
## 5. What relies on these registers later
Receive and unkey (PLL B): 15, 23, 9, 165, 166. Key-up (PLL A, CLK2): 15, 22, 9, 167, 149; register 24 keeps CLK2 low in receive. The
key-up's and unkey's own writes are still not read back.
## 6. The quiet radio of 23 Dec
- **Would cure:** a wrong value in 9, 15, 22-24, 149 bit 7, 165-167 or the receive state, left from an earlier run or a lost write.
- **Would not:** a fault in the receive chip, the amplifier, a switch, a supply, or in 183 or 187.
- It is not shown to be the cause: that day's reads fit our values as far as they showed, rewriting every register at 14:56 UTC didn't
  bring signals back, and **PLL B was locked in the 15:15 UTC record**: register 0 read 0x10 in all 6 places of the second copy where bit 6 shows. The
  first report said that wasn't proven, and "later bytes mostly 0"; both were wrong. PLL A's lock doesn't show in that record.
## Next
1. The image is 776 B too big in bank 1 until #468 is on master: the coordinator merges master in, then queues `fw clk-start test_clkregs
   test_clkbus test_osc_own test_txchain`. This change adds code; its size is not known before that build.
2. The receive-only run above. 3. The full merge check.
