# stock-377: what the stock V3.7.7 changed from V3.7.2, TX first
Brief `docs/briefs/stock-377.md`. Static only: no device, SWD, serial port or build. Old: V3.7.2, the SWD backup's app (`tools/stock-ana.sh`). New: V3.7.7, the owner's `FW-NEW.bin` (1,369,200 bytes, SHA-256 f5886b47fd371b2e...), read in place and copied only to scratch. Both loaded at `0x08020000`: same initial stack `0x2407fff8`; reset `0x080303e9` (old), `0x080301c5` (new); with that base the new image's literals resolve to its own strings. Listings, a function matcher and a window differ (all in scratch, deleted at the end). No unit values; the stock in our own words. Old address first, new second (old → new). "Same" means the same instructions once registers, block order and the moved fields below are set aside, not a measurement. Inferences are marked.

## 1. Matching (high for the method; each pair below was also read by hand)
- Functions: 6073 (old) and 6722 (new); 4338 paired, 2215 of them byte-for-byte equal once addresses are taken out, the rest by strings, unique code and call-graph votes.
- RAM moved: the radio state `ts` `0x2405d3a0` → `0x2403e7a0`; the settings store `0x24017014` → `0x24018644`; `0x2405e1ec` → `0x2403f5ec`; the expander caches `0x24000b20` → `0x24000b24` (voted from literal pairs in equal functions).
- `ts` fields up to `+0x11d` keep their offsets (`+0x1c`, `+0x27`, `+0x50`, `+0xab`, `+0xb3`, `+0x11d` read at the same places); from `+0x16d` on each is 4 lower (`+0x16d` → `+0x169`, `+0x17f` → `+0x17b`, `+0x1a6` → `+0x1a2`, `+0x454` → `+0x450`, `+0x5a2` → `+0x59e`, `+0x5bd` → `+0x5b9`, `+0x5cf` → `+0x5cb`). Where between `+0x11d` and `+0x16d` the 4 bytes went: not traced yet.

| Routine (tx-current, tx-power-b, HWR) | old → new | Status |
|---|---|---|
| PG10 press (case) | `0x080951f8` → `0x08095c8c` region; PA9 write `0x0809529c` → none | changed (item 2) |
| TX request | `0x080460e0` → `0x0804675c` | same |
| band switch (PB1 HF, PA9 V/UHF) | `0x0806d1a0` → `0x0806e274` | same |
| PA9 set helper | `0x0806d164` → `0x0806e238` | same; one caller in each, the band switch's V/UHF branch |
| unkey pins (PA9 low, exp 2 bits 3-4 low) | `0x0806d174` → `0x0806e248` | same |
| PTT held (PC2 or PG10 low) | `0x0806d1d4` → `0x0806e2a8` | same |
| exp 1 bits 8-10 | `0x0806d524` → `0x0806e5f4` | same |
| exp 5/6 source code by band | `0x0805ccc4` → `0x0805cee4` | same |
| exp 2 HF/VHF split | `0x0806cfc4` → `0x0806e09c` | same |
| exp 0 bit 2, exp 7 bit 15 | `0x0806cd60` → `0x0806de3c` | same |
| DAC1 ch1 rule, setter | `0x08045590` → `0x08045c08`; `0x0806cf28` → `0x0806e000` | same |
| DAC1 ch2 rule, setter | `0x08045f54` → `0x080465d4`; `0x0806cf58` → `0x0806e030` | same |
| BK4819 frequency | `0x08046d3c` → `0x080473d8` | changed (item 2) |
| BK4819 PA word | `0x0805f2e8` → `0x0805f438` | changed (item 2) |
| BK4819 transmit-on | `0x0805f4ec` → `0x0805f63c` | changed (item 2) |
| BK4819 unkey writes, 0x43 word | `0x0805f5e8` → `0x0805f738`; `0x0805f454` → `0x0805f5a4` | same |
| TX I/Q gain pair | `0x080349e0` → `0x08034968`; `0x08034980` → `0x08034904` | same |
| HF drive rule | `0x08045978` → `0x08045fe0` | changed at its end (item 2) |
| V/UHF test | `0x0804ee70` → `0x0804f3d0` | in progress |
| TX/RX switch | `0x080473e8` → `0x08047a80` | in progress |

## 2. TX, what changed
- **PA9 at the mic's PTT press: removed.** Old: the press sets `ts+0x1c` = 1, writes GPIOA BSRR `0x200` (PA9 high) at `0x0809529c`, then raises the TX request. New `0x08095d22`-`0x08095d2a`: `ts+0x1c` = 1, then the TX request, no pin write. In the whole new listing PA9 goes high only through the helper `0x0806e238`, whose one caller is `0x0806e290`, the band switch's V/UHF branch. The PA9 BSRR byte pattern (mov 0x200, strh to +0x18) occurs 3 times in V3.7.2 and 2 in V3.7.7, the press's being the one gone; V3.7.6 also has 2 (so the change came in V3.7.6 or before; its notes list "handset PTT power match": the link is an inference). High.
- **FM straight from the BK4819 from 28 MHz, not 17.** The frequency set `0x080473d8`, the PA word `0x0805f438` and the transmit-on `0x0805f63c` each compare f with 28,000,000 (f >= 28 MHz) where V3.7.2 compared with 16,999,999 (f > 16,999,999). So FM from 17 to 28 MHz now goes the HF way (Si5351, TX IF); 10 m FM and up go the BK4819 way. High.
- **FM BK4819 way: 200 ms, not 150 ms, before the TX enable** (`0x0805f6b6`-`0x0805f6bc`, then 0x30 0xC1FE). The HF way's wait: unchanged in the diff. High.
- Left in progress: the HF drive rule's end, the TX/RX switch, the meter and its trims, the protections.

## Next
Items 2 (rest), 3, 4, 5.
