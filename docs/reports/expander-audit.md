# expander-audit: which chip each stock expander access reaches, and the receive levels

Brief `docs/briefs/expander-audit.md`. Static reading of the stock app (`tools/stock-ana.sh`), docs only. Rows are the stock's objects at 0x24000b20 in memory order (7-bit 0x26, 0x25, 0x22, 0x23, 0x24, 0x20, 0x21, 0x27).

## 1. Stock accesses (high, unless marked)
- Helpers, each taking an object pointer: `0x0805ecec` (one bit: object, bit, level), `0x0805ece4` (whole output word), `0x0805ecdc` (cached output), `0x0805ecf4` (one port byte), `0x0805ebac` (any register), `0x0805ecfc` (a field through a pin descriptor that holds an object pointer, mask and shift). Every write found goes through an object; the eight object addresses have 169 code references.
- The one access by bus address constant: the board variant read `0x0806cd4c`, called from start-up `0x0806d250`, reads input port 0 of 8-bit address 0x4C and keeps bits 6-7. 0x4C is 7-bit 0x26: object 0, our row 0, whose bits 6-7 are the stock's inputs (configuration 0x00C0). Not expander 6.
- Start-up `0x0805ed04` writes each object's configuration register from object 0 onward.
- Source select (`0x0805cc00`, `0x0805cbb4`, `0x0805cc70`, `0x0805cce8`, driven by the source state `0x0805ccc4`): row 6 holds three 4-bit codes. Bits 0-3: row 6 bit 12 high, code written, row 5 bit 14 low, a short wait (`0x0805cbf4`), row 5 bit 14 high. Bits 8-11: row 6 bit 14 high, code written, row 5 bit 10 low, wait, high. Bits 4-7: row 6 bit 13 high, code written, row 5 bit 10 low, row 6 bit 13 low (medium: the same strobe as 8-11, bit 13 likely selects the latch). Row 5 bits 9 and 13: a 2-bit code from `0x0805ef10`, 0 0 for the receiver.
- Row 1 bit 14: set when setting byte `+0x24c` is non-zero (`0x0806ccf8`). Row 1 bit 2: a named pin through the descriptor table (`0x0805eec8`, its special case 1). Row 2 bit 11 high in `0x0806d436`; row 4 bits 9, 15 in `0x0806bc70`/`0x0806bd06`; row 3 bit 12 `0x0806cc60`; row 7 whole word `0x0806cec8`. All by object: the earlier band-path traces (exp 3, 4, 7) name the right chips.

## 2. Our references
| Place | Says | Right? | Fix |
|---|---|---|---|
| `hardware-reference.md` variant bytes | variant from "expander 6 (0x4C)", pins outputs driven low | wrong | fixed here: row 0, inputs |
| `hardware-reference.md` bit table rows 5, 6 | "TX side", group with exp 6 | wrong role | fixed here: source latch |
| `hardware-reference.md` bus | 0x4C read directly | right | row named |
| `radio-trace.md` source state | code in exp 5's low nibble, pulses exp 6 | swapped | fixed here |
| `rx-switch.md` lines 12, 13, 36 | expander 6 (0x4C); A is 2 on our board | wrong | fixed here (16, 31, 48 left as history) |
| `broadcast-fm.md`, `swd-reads.md` | variant A from exp 6 inputs | wrong | note added |
| `rf-switch.md`, `expander-bus.md`, exp 3, 4, 7 band path | by object | right | none |
| fork `pmr171_rfpath_glue.c` start-up | `expander_read_inputs(..., 6, ...)` | wrong: reads row 6 (0x21) outputs, always 0, so A is always 2 | code: row 0 |
| `firmware/rfpath/rfpath.h` lines 11, 65 | "expander 6 port 0 bits 6-7" | wrong | code comment: row 0 |
| `firmware/expander/expander.c` rows 1, 5, 6 comments | "set on key" | wrong (section 4) | code: comments and levels below |

## 3. Receive levels (the bits `panel-diag-run.md` lists)
- Row 6 bits 2, 4, 5, 7, 9, 11: the three source codes 4, 0xB, 0xA; 4 is the receive code the source state writes last (high). Row 6 bits 12, 14: left high by every code write (high).
- Row 5 bits 10, 14: strobes, high at rest (high). Row 5 bits 9, 13 low: receiver source (high).
- Row 3 bit 11: the low-pass coil strobe, high at rest; bit 10 the driver enable (medium). Row 2 bit 11: set high at start-up (medium); bits 12 high, 13 low: not traced. Row 1 bit 14: follows `+0x24c` (high). Row 4 bits 7, 12: the band-code writer (medium, same on every band read). Row 7 bit 11: not traced.
- Start-up order: the latches take a code only on the strobe's rising edge. Holding row 5 bits 10, 14 high from the first write is right, but the codes in row 6 are not latched until a pulse: our start-up must write row 6, then pulse row 5 bit 14 and bit 10 low then high, as the stock does. Row 3: write bit 11 high with or before bit 10, never a falling edge of 11 while 10 is high (a coil pulse).

## 4. TX-side bits
- Receive levels (SWD copy): row 1 bits 2, 3, 7 high; row 5 bits 10, 14 high, 9, 13 low; row 6 bits 12, 14 high, 13 low; row 4 bits 8, 15 low; row 2 bits 1-4 low.
- "Set on key" is wrong for row 1 (high at rest; what key does to them is not traced), row 5 bits 10, 14 and row 6 bits 12-14 (strobes and latch enables, moved on every source change, receive included). On key the source state writes code 5 (state 0) and 7 (state 1) through the same latch. Row 2 bits 3/4 set on key and cleared on unkey (earlier trace). Key-up and unkey order for rows 1 and 4: not traced (budget).

## Proposed start-up table (address, output, polarity, configuration, tx_side)
| Row | Now | Proposed | Why |
|---|---|---|---|
| 0 | 0x26 0x4000 0 0x00C0 0 | unchanged | variant read moves here |
| 1 | 0x25 0x0002 0 0 0x008C | 0x25 0x408E 0 0 0x008C | bits 2, 3, 7, 14 high in receive |
| 2 | 0x22 0x2040 0 0 0x001E | 0x22 0x1840 0 0 0x001E | bits 11, 12 high, 13 low |
| 3 | 0x23 0x0000 0 0x0003 0 | 0x23 0x0C00 0 0x0003 0 | strobe and enable high |
| 4 | 0x24 0x0000 0 0 0x8100 | 0x24 0x1080 0 0 0x8100 | bits 7, 12 high |
| 5 | 0x20 0x0000 0 0 0x6600 | 0x20 0x4400 0 0 0x6600 | strobes high; then the pulses above |
| 6 | 0x21 0x0000 0 0 0x7000 | 0x21 0x5AB4 0 0 0x7000 | codes 4, 0xB, 0xA, bits 12, 14 high |
| 7 | 0x27 0x0003 0 0 0 | 0x27 0x0803 0 0 0 | bit 11 high (role not traced) |
Row 6's low nibble moves on key (code 5): add 0x000F to its `tx_side` when the source state is ported, with the receive and FM codes let through.

## Checks
- `make -s -C firmware check test` on `00ec00b` (docs only): exit 0, after `git submodule update --init` (the first run failed on the missing FT8 submodule header, not on this change).

## Next
1. Code job: glue reads row 0 for variant A (and `test_rfpath` with it), `rfpath.h` comments, the table above, and a start-up pulse of row 5 bits 14 and 10 after row 6 is written.
2. Trace key-up and unkey order for rows 1, 2, 4 and the source state's code 5 and 7 before any TX image; row 2 bits 12, 13 and row 7 bit 11 roles.
