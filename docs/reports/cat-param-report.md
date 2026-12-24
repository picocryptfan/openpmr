# cat-param-report: the 0x2E param-report bytes 14 and 17-20 (static)

Independent static RE of a stock PMR-171 flash image (UHSDR ForQ900-H7-V6-171,
version string **V3.7.6**), contributed from outside the project. Addresses here
are running addresses of that image (written at `0x08020000`), so they differ from the V3.7.2 SWD backup used in
`docs/reports/cat-unknown.md` (dispatcher `0x08058380`, not `0x08057b28`; `ts` =
`0x2403e784`, not `0x2405d3a0`). The **wire layout** below is version-independent;
the `ts` offsets are not, so they are omitted on purpose.

These are the five positions `firmware/cat/cat_dispatch.h` flagged as `CAT_P_14`
("untraced, the app reads it as the span") and `CAT_P_17..CAT_P_20` ("untraced
setters"). The dispatcher is at `0x08058380` (opcode = jump-table index, so the
table index is the opcode byte). The 0x2E GET reply is built by `0x0804b0a4`:
`[len=0x21][op=0x2E]` then the 30 param bytes in `enum cat_param_pos` order; 0x2E
is GET-only (it ignores any trailing bytes). The matching SET opcodes write the
live state the builder reads back.

| byte | param | set opcode | wire value (GET) | range | notes |
|---|---|---|---|---|---|
| 14 | spectrum span | 0x22 | **5 - span** (inferred) | 0-5 | same inverted-readback family as ref (`0x15 - v`) and speed (`31 - v`); the `5 - v` form is inferred from that family, not traced through the span setter. HW span `20 * v`. The app reading byte 14 "as the span" gets the inverted code. |
| 17 | TX subaudible tone | 0x26 d0 | tone **index** | 0-56 | a CTCSS table index, not a frequency. The `0x26` handler clamps the index to 0-56. Already filled in `pmr171_cat_glue.c` from `fm_subaudible_tone_gen_select`. |
| 18 | RX subaudible tone | 0x26 d1 | tone **index** | 0-56 | ditto, `fm_subaudible_tone_det_select`. |
| 19 | FM tone burst | 0x26 d2 | raw | 0-2 | the stock's `+0x230`, L-Voice in `docs/reports/settings-trace-2.md`: UHSDR's `fm_tone_burst_mode`, 0 off, 1 1750 Hz, 2 2135 Hz. The `0x26` handler (`0x08058b80`) clamps d0/d1 to 0-56 and d2 to 0-2. |
| 20 | untraced | none | raw byte | - | GET-only: there is **no set opcode in the dispatch table** ("untraced setter" is a misnomer - there is nothing to set). The underlying value is a u16; the builder emits one byte. Its meaning is not traced. |

## What this unblocks (left for the maintainer, needs the build + a device)
- `glue_fill_params` can now fill byte 14 (`out[CAT_P_14] = 5 - span`) and byte 19
  (`ts.fm_tone_burst_mode`) instead of leaving them 0; both are currently zero.
- Bytes 17/18 are already correct in the glue; only the enum names were stale.
- Whether the stock's 0-56 CTCSS **index** space matches UHSDR's
  `fm_subaudible_tone_*_select` ordering is a separate on-device check.

## Cross-references
- `firmware/cat/cat_dispatch.h` `enum cat_param_pos` (comments updated to match).
- `docs/reports/cat-unknown.md` 0x26 row and the `cat_ctl_map` d2 note (the FM tone
  burst, set by 0x26 d2 since #144).
