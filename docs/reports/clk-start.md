# clk-start: the clock chip's start writes and checks every register it relies on (28 Dec 2026)

Branch `clk-start` from master 10426a874. Code b6a2f2a0b, test masks 64f492133. Tested on a computer only: no radio, no firmware build.
Replaces #394. Its release part, 519f4de05, could not be carried as it was: on the radio its read-back can't pass.

## Before it merges: one receive-only run on a radio
TX is refused until the read-back passes. The way it reads was worked out from one radio's records and has never run on one.
If it doesn't work there, that radio receives and doesn't transmit. `run.py diag` must say `clock chip: confirmed` first.
## Why a plain read-back fails
- The FM broadcast chip answers at the clock chip's address, 0x60, and both drive the data line: a read is the AND of the two.
- The record of 23 Dec (`raw-151517.bin`, 64 long reads after our start) fits one rule in every byte of its second copy: byte 0 is ANDed with the
  register number sent, byte 1 with the first value byte of the last write to 0x60 (0xFC there), bytes 2 to 5 are nearly always 0.
- So the start writes 0xFF to register 3 (all outputs off, as the stock's start does) and reads each register as byte 1. The last
  row, register 3 = 0xFC, is read as byte 1 and as byte 0 and the two joined.
- An acknowledge proves nothing: the FM chip gives it too. That holds for the key-up's writes as well.
## 1. What it writes
| Register | Value | Against the brief |
|---|---|---|
| 9, 15, 24, 165-167 | 0x00 | as asked: AN619's reset values |
| 22, 23 | 0x80 | AN619 prints 0x00, but the radio's chip read 0x80 there and in 20 and 21. Bit 7 powers down outputs this part hasn't got; bit 6, the one we rely on, is 0 either way |
| 2 | not written | master's rule since ad1ff9ce1: interrupt masks, reserved low bits, read 0x02 |
| 183 | not written | master's rule: the stock sets 8 pF, power-on is 10 pF, and a change moves every frequency. Shown in `diag` |
Then the receive state, both PLLs reset, outputs on. Three tries a row. AN619 is Rev. 0.6, the copy in the tree. 149 and 187 have no
printed reset value: read for `diag`, not written, not judged.
## 2. When a write never reads back
- **TX:** `Pmr171Osc_Confirmed()` stays false and `radio_management.c`'s key-up check refuses every key-up, TUNE included, and drops a held PTT.
- **Receive:** the rest is still sent and the outputs go on. The main loop sends the whole start again, 10 rounds 2 s apart, then stops
  until a restart. Only in receive, with nothing asking to key and FM radio closed. Receive can drop out during a round.
- **Time:** a step is under 1 ms and a pass takes at most 8 steps, under 8 ms (calculated, 5 us a half bit). The longest pass on record is
  152.7 ms, and 34 ms before FT8 was opened (`cpu-idle.md`).
- **The user sees** "check failed" in red at start-up, and "TX off: clock chip check failed" at a PTT. The links get code 49, the existing
  "can't tune that freq". A number of its own needs the coordinator: `codes.md` says 80 is free, but master has 80 and 81.
- A chip that isn't found at all now refuses TX too. Before, it didn't.
## 3. What relies on these registers later
In `firmware/si5351/si5351_plan.c`:
- Receive state and unkey, lines 86 and 87 (PLL B): 15, 23, 9, 165, 166.
- Key-up, lines 107 to 119 (PLL A, CLK2): 15 (PLL A from the crystal), 22 (fractional), 9, 167. Register 24 keeps CLK2 low in receive.
- Nothing there writes any of them. Spread spectrum (149 bit 7) acts on PLL A only, so a wrong one would reach TX alone: `diag` shows it.
On the model, all 256 registers match the old start's after power-on, after key-ups at 5 TX IFs and after each unkey.
## 4. Tests at 64f492133
- `test_clkregs`, new, 10,239 checks: 500 random states left by the last run; every bit relied on, stuck; every write lost in turn; short
  silences; a bus dead from the start or part-way; an FM chip that never lets go.
- `test_osc_own`: the main loop's rounds, the bounds, the gate. `test_txchain`: the refusal beside every other. `test_osc_read` isn't on master.
- 45 test programs that use the changed files: 0 failures. `test_run.py`, the diag rows: 41 passed. ARM syntax: 39 files, 0 errors, plain and rx.
- Nine broken copies, 519f4de05's read-back among them, each fail a test.
- Existing tests changed: `test_osc_own` allows the added writes; six others got a stand-in or the new rows.
- Not tested: the PLL reset (177 clears itself, so a lost one can't be seen).
## 5. The quiet radio of 23 Dec
- **Would cure:** a wrong value in 9, 15, 22-24, 165-167 or the receive state, left from an earlier run or from a lost write.
- **Would not:** a fault in the receive chip, the amplifier, a switch, a supply, or in 149, 183 or 187.
- It is not shown to be the cause, and the evidence leans against it: that day's reads fit our values as far as they showed, and rewriting
  every register at 14:56 UTC didn't bring signals back (`clk-write`, then still quiet at 15:21).
- "PLL B locked", said that day, isn't proven: those bits were hidden. `diag` now reads the status where they show.
## For the TX review
1. The gate's place and that no key-up goes round it. 2. Refusing TX on a read-back proven on one radio's records. 3. Outputs off at start
and in each round, never while keyed. 4. Key-up and unkey writes still aren't read back. 5. 183 and 2 left out, against the brief.
## Next
Build: `fw clk-start test_clkregs test_osc_own test_txchain`. Then the receive-only run: `run.py diag`, S-meter before and after.
