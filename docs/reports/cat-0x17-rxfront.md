# cat-0x17-rxfront: 0x17 is the RX front-end band select on expander 4 (static)

Code addresses here are running addresses of the V3.7.6 image, which is written at
`0x08020000`. Static analysis of V3.7.6: read in the code, not checked on a radio.

Independent static RE of a stock PMR-171 image (UHSDR ForQ900-H7-V6-171,
**V3.7.6**), contributed from outside the project. `docs/reports/cat-unknown.md`
catalogued the stock CAT commands from the V3.7.2 SWD backup and didn't reach
`0x17`; this reads the `0x17` case in the V3.7.6 image. It is a receive-side band
control, separate from `0x45` (`docs/reports/cat-0x45-rxlo.md`): `0x45` reprograms
the SPI4 RX-LO PLL, while `0x17` sets the front-end filter and input on expander 4.
`ts` is `0x2403e784`. No stock listings; words and addresses only.

## The command

`0x17`'s case is the handler at `0x08058746`. It takes the one data byte (the first
payload byte, `ts+0x51a`), stores it at `ts+0x1f`, and calls the front-end band
routine `0x0806d750` with the frequency object (`[ts+4]`) and that byte. Then, if
`ts+0x60` bit 1 is set, it redraws the spectrum through `0x0804c6a4` (the same scope
draw path `0x080b84b4` that `0x23`/REF uses); otherwise it returns. The reply is an
echo (the handler returns 0).

So the host byte at `ts+0x1f` is a front-end **input select**, applied for the
current frequency, and the change is reflected on the scope when the spectrum is up.

## What the routine does

`0x0806d750` walks a band table at `0x24000d80` and picks the band the current
frequency falls in: each entry's edge is in MHz, scaled by 1,000,000 and compared
against the frequency in Hz. The table lives in RAM, so its edge values aren't in
the static image; an earlier reading had the edges near 12, 30, 60, 108, 240 and
960 MHz (six edges, seven bands — the routine's per-band branch is a seven-way
jump). Treat those numbers as the earlier reading, not re-confirmed here; the
per-band structure is what the code shows.

For the chosen band it drives expander 4 (object `0x24000b34`) one pin at a time
through the pin setter `0x0805f4a8`: pins **9, 10, 12, 11** carry the band code. The
stored byte at `ts+0x1f` then picks the input: **0** sets pin 15 low, pin 7 high,
pin 8 low; **1** sets pin 15 high, pin 7 low, pin 8 high.

## How it fits

This is the same expander-4 band mechanism the receive-path work drives on a
receive change (`docs/briefs/bk4819.md`, `docs/briefs/exp4-pins.md`: pins 9-12 as
the band code on expander 4). `0x17` is the host-facing way to set it, keyed by the
frequency, and it also moves pins 15/7/8 for the input — which that work leaves at
their start-up receive level. No contradiction: one mechanism, reached two ways.

The channel-record table in `docs/stock-firmware.md` lists a separate "+0x17" (a
byte inside a channel record); that is unrelated to this command.

## Confidence

Static, V3.7.6: the command's byte path (`0x08058746`), the call into `0x0806d750`,
the frequency-keyed band table (`0x24000d80`, MHz) and the expander-4 pin writes
(`0x0805f4a8` on `0x24000b34`) are read straight from the image. Not checked on a
radio. The band-edge values are in RAM and are given only as an earlier reading.
