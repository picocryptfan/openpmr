# cat-0x66-uid: the stock's 0x66 value appears to be the STM32 unique ID (static)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. Before 23 Dec 2026 this report gave them 0x20000 lower (file offset + `0x08000000`); RAM addresses were right.

Static analysis of V3.7.6: read in the code, not checked on a radio.

Independent static RE of a stock PMR-171 image (UHSDR ForQ900-H7-V6-171,
**V3.7.6**), contributed from outside the project. It resolves the value that
`0x66` reports, which `firmware/cat/cat_dispatch.h` (and `docs/reports/cat-fix.md`,
`cat-trace.md`) carried as a guess ("a tick"). Tool: `arm-none-eabi-objdump` on
the raw image.

## Finding

As read in the code, the stock's `0x66` appears to return word 0 of the
**STM32H7 96-bit unique device ID** (the chip's serial number), not a timer tick.

The V3.7.6 handler calls a getter (`0x0806f344`), which calls `0x0806f328`.
That inner routine loads the pointer constant `0x1FF1E000` and reads three
32-bit words from it at offsets `+0x800`, `+0x804`, `+0x808` — i.e. from
`0x1FF1E800`, `0x1FF1E804`, `0x1FF1E808` — and returns them. `0x0806f344`
hands back word 0 (from `0x1FF1E800`), which the `0x66` handler sends
big-endian.

`0x1FF1E800` is the STM32H743 unique-device-ID register base (RM0433,
"Unique device ID register (96 bits)"), so those three words are the chip's
96-bit serial, and `0x66`'s 32-bit value reads as UID word 0.

## 0x66 reply layout (V3.7.6)

The handler (`0x08059312`) builds the reply as:

| byte | source | meaning |
|------|--------|---------|
| +0 | const `8` | a type/length marker |
| +1 | `ts+0x517` | the current opcode / idle byte |
| +2 | `ts+0x5A2` | the model byte (set by `0x67`, read by `0x53`) |
| +3..+6 | UID word 0, big-endian | the chip unique ID (read in the code) |

So the stock's reply appears to carry the model identity (`ts+0x5A2`, already
known) plus the chip UID.

## Cross-version note

Addresses are from the V3.7.6 image, so they differ from the V3.7.2 backup the
project's reports use (there the value comes from `0x0806d88c`). The value's
meaning - the STM32 unique ID - is architectural (the `0x1FF1E800` register is
the same on every build), so it is very likely the same on V3.7.2.

## Ours

Ours sends a tick there on purpose (`glue_tick` in `pmr171_cat_glue.c`) and
should never send the raw ID: the ID identifies one radio for good, and a value
on the CAT wire ends up in app logs and bug reports. If a PC program ever needs a
stable value in this field, a hash of the ID with a per-install salt would do.

Static RE only; not read off a radio.
