# clk-start: the clock chip's start writes and checks every register it relies on (28 Dec 2026)

Branch `clk-start`, #470, from master 10426a874. Code: b6a2f2a0b, 14bf7268f, then made simpler after the second review: 07c550aba and
ce5e04d80, and the third review's two mends: ed7382e08. Tested on a computer only: no radio, and no firmware build of it yet. Replaces #394, whose read-back can't pass on the radio.

## Before it merges: a receive-only run on a radio
The way it reads was worked out from one radio's records and has never run on one. Wanted, `run.py diag` after each: a restart, a restart
after a broadcast FM listen, and a cold power-on (the owner's hand on POWER).
- A pass: `clock chip: confirmed; 0 tried again, 0 not acknowledged; 0 later rounds`, PLL B locked, 149 spread spectrum not seen on.
  PLL A is only noted: the start doesn't write its divider (26 to 33), only a key-up does, so whether it locks before one is not known.
- "not checked" is no proof of a fault and TX works, but the way it reads doesn't hold there: note the bits and the register it names.
- S-meter and noise floor on several bands against `master`'s image, same antenna: the status read sends the FM chip 0xFF as well.
## 1. Reading past the FM chip
- The FM broadcast chip answers at the clock chip's address, 0x60, and both drive the data line: a read is the AND of the two.
- The record of 23 Dec (`raw-151517.bin`, 64 long reads after our start): byte 0 is ANDed with the register number sent, byte 1 with the first
  value byte of the last write (0xFC in the second copy), bytes 2 to 5 are nearly always 0, and from byte 6 on the FM chip sends 0x58, 0x04 over and over.
- So the start writes 0xFF to register 3 (all outputs off, as the stock's start does) and reads each register as byte 1.
- **A 1 in a read is always the clock chip's own. A 0 proves nothing**, and neither does an acknowledge.
## 2. What it writes
| Register | Value | Why |
|---|---|---|
| 9, 15, 24, 165-167 | 0x00 | AN619's reset values (Rev. 0.6) |
| 22, 23 | 0x80 | AN619 prints 0x00; the radio's chip read 0x80. Bit 7 powers down outputs this part hasn't got, bit 6, the one we rely on, is 0 either way |
| 149 | bit 7 cleared, only when it reads 1 | spread spectrum on PLL A, which only a key-up uses |
| 2, 183, 187 | not written | 2: reserved bits, read 0x02. 183: the crystal's load, a change moves every frequency. 187: no printed value. 183 and 187 are shown in `diag` |

Then the receive state and both PLLs reset. One try is all of that, one 0xFF, 5 ms, and every register read twice over, about 17 ms apart; then
the outputs on, and register 3 read. Anything not right: the whole try again, three at most.
## 3. The rule
| Result | When | TX | Start-up screen | Rounds |
|---|---|---|---|---|
| confirmed | both times over, every bit read right, each 1 that belongs there showing | yes | ok | none |
| wrong | a bit reads 1 where a 0 belongs, in every one of the three tries | no | "check failed", red | 10, 2 s apart |
| silent | a write or read not acknowledged three times in a row, 5 ms apart, or no chip found | no | "check failed" or "not found", red | 10; the first one answered finds the chip |
| not checked | anything else | yes | "not checked", not red; `diag` lists the bits | none |
- **Letting go.** A chip proven wrong keys again only after two later rounds that are "confirmed". Most rows that matter (9, 15, 24, 149, 165-167)
  hold only 0s, so a read of one of them can't show that the FM chip has let go; the other rows of the same pass do. With one such round, 1 of
  1,095 wrong chips was let go when each bit is hidden in 1 % of reads; with two, 0. So on a radio whose FM chip always hides some bit, a chip once
  proven wrong stays refused until a restart, even if a round puts it right.
- **What the rule gives up.** A bit stuck at 0 where a 1 belongs is a warning, not a refusal: 29 of the 248 (in 3, 16-18 and the dividers). So
  is a 1 that shows in one or two of the three tries. 149 bit 7 seen only in the last try is cleared then, and not read again.
- A refused PTT says "TX off: clock chip check failed", code 82 (`codes.md` has it; the next free is 83).
- Rounds run only in receive, no PTT asked, FM radio closed. Their waits count from the pass after the one that asked, so the bus steps don't use
  them up; the status read (21 ms after the PLL reset) waits the same way. Waits never block the main loop.
- **Time**, counted on the real `softi2c.c` at 5 us a half bit: a good start 50.3 ms (29.4 on master), some bits hidden 146.6 ms, no chip at all 25.7 ms.
  A step 0.93 ms at most, 8 steps 4.87 ms. A round has the outputs off up to 135 ms with a pass every ms, 362 ms with one every 10 ms.
- **Size**: `si5351_regs.c` and `.h` 274 lines (327 before), the glue's own part 118 lines added (116 before). The two lists of bits take 74 bytes of RAM.
## 4. Tests, at 12d11edb2, and at ed7382e08 for the third review's mends
- **At ed7382e08:** `test_clkregs` 149,657 checks, `test_clkbus`, `test_osc_own`: 0 failures. Two new cases, each failing with its mend undone:
  all three probes silent at the start, then good (before: TX refused until a restart; now back after one round); a 1 in the first or second
  try, then a silent bus (before: "wrong"; now "silent", right in the next round).
- **A good clock chip, refused in 0 of:** 256 sets of held bits; 57,630 starts with a held set let go in any one read (the review's 28,683 were on the
  older, shorter start); 480 delays of 50 us to 12 ms (up to 5 ms all confirmed at the first try); 3,200 starts with bits hidden at random in 0.1 to
  99.9 % of reads and a write lost.
- **Each bit stuck at 1 where a 0 belongs, refused:** 219 of 219 with a steady FM chip; 2,190 of 2,190 with 1 % of reads hidden; 7,884 of 7,884 with
  the FM chip 0 to 12 ms late. None called confirmed. Then let key within 10 rounds, 1 % hidden: 0 of 1,095.
- **Broken copies:** 30 of 30 caught, each by a test that ran and failed. The review's 8 are among them: no wait, a silent read, silence at the look
  registers, the last write tried once, register 3 judged on any try, the start-up screen's "ok" for "not checked" (its two lines are cut out of
  `ui_driver.c` and run), one try or one sweep as proof, a round keeping the last one's count.
- 15 test programs that link the changed files: 0 failures (`test_clkregs` 149,645 checks; `clkbus`, `osc_own`, `si5351`, `spur`, `txcarrier`,
  `txsweep`, `txrxswitch`, `unknown_board`, `txc_glue`, `txchain`, `txrefuse`, `txrefuse_glue`, `refusal_send`, `rfp_startup`). ARM syntax: 6 files,
  0 errors. `test_run.py`, clock chip and diag rows, on 07c550aba (its files unchanged since): 36 passed. Not run: the full host suite.
- Changed on purpose: the checks that a 0 is proof (rule (c)) are gone, and with them the cases for register 3's bits 3 to 7, which no longer matter.
- Not tested: a lost PLL reset (177 clears itself); the FM chip's first byte, taken as the register number, for register 3 bits 0 and 1.
## 5. What relies on these registers later
Receive and unkey (PLL B): 15, 23, 9, 165, 166. Key-up (PLL A, CLK2): 15, 22, 9, 167, 149; register 24 keeps CLK2 low in receive. The
key-up's and unkey's own writes are still not read back.
## 6. The quiet radio of 23 Dec
- **Would cure:** a wrong value in 9, 15, 22-24, 149 bit 7, 165-167 or the receive state, left from an earlier run or a lost write.
- **Would not:** a fault in the receive chip, the amplifier, a switch, a supply, or in 183 or 187.
- It is not shown to be the cause: that day's reads fit our values as far as they showed, rewriting every register at 14:56 UTC didn't
  bring signals back, and **PLL B was locked in the 15:15 UTC record**: register 0 read 0x10 in all 6 places of the second copy where bit 6 shows.
  PLL A's lock doesn't show in that record.
## On a radio (28 Dec 2026, receive only, image bcc123327)
20 restarts by the probe, `run.py diag` after each: 20 of 20 "confirmed", 0 tried again, 0 not acknowledged, 0 later rounds, PLL A and B locked, spread spectrum not seen on. 7.130 MHz read 67 to 69 dB after every one; noise floor and S-meter at six frequencies as before the install. Left: a restart after a broadcast FM listen, and a cold power-on.

## Next
1. Master is merged in (efdcfba47). The coordinator queues `fw clk-start test_clkregs test_clkbus test_osc_own test_txchain`. The size in
   bank 1 is not known before that build. 2. The receive-only run above. 3. The full merge check.
