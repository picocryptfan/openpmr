# radio-trace: the app list's selection, MESSAGE, RADIO's audio and chip

Brief: `docs/briefs/radio-trace.md`. Static reading of the V3.7.6 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh`. No device, no build, no code changed. `ts` = `0x2405d3a0`. Running record; written 29 Nov 2026 UTC.

## Findings so far
- The app list's dialog callback is `0x08091604` itself (passed to the dialog create call at `0x08092f56`). Its notify branch only asks the source widget's id and drops it: the selection is not handled there (high).
- `ts+0x64` is a bit mask of the open screen. Its close dispatcher `0x08059430` calls one close routine per bit; bit 0 is RADIO (`0x080579ac`, a toggle: opens when the bit is clear, closes when it is the only bit set) (high).
- The brief's `0x0806b0f0` and `0x0806b094` are not RADIO's: they set up and tear down a network connection (an address from 4 bytes and a port, then five callbacks cleared and a close) (medium on what they are, high that they never touch the FM chip).

## Next
RADIO open/close audio switches (`0x0806d418` indexes 0 and 2, `0x0805ccc4(3)`), the chip routines `0x0806b59c`, `0x0806b4b8`, `0x0806b560`, then the app list's selection (the key handler that reads the icon view).
