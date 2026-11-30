# save-trigger-2: a save that keeps the radio running, the power-off's end

Job of 30 Nov 2026 02:33 UTC, Opus high, branch `save-trigger-2` from `627b6b9`. Read only: no device calls, no code changes. Same image, cache and full listing as save-trigger (`STOCK_ANA_DIR=~/Work/pmr171-ana-save-trigger`); callers from `bl` sites and a word scan of the image, not ana.py's callers.

## 1. A1 (`0x0805959e`): leaving the menu with a long press
- `0x0805959e` is in the key handler `0x08059554`. It has no `bl` caller; its one pointer is at `0x080e897c`, in the key table that starts at `0x080e8968` (entries of key id, short-press handler, long-press handler; listed from `0x080e8774`). Its entry is key id `0x0a`, short `0x0805929d`, long `0x08059554`: A1 is a long press of key `0x0a` (high).
- The same table holds key `0x10` with short `0x0804fbd9` and long `0x08056348` (B1, power off), which fits the manual's power key (short cycles the meters, long turns it off). So this is the main screen's key table (high).
- What the handler does (high): when the menu flag `0x2405D3A0+0x5d` (or `+0x58`) is clear, it opens: sets `+0x5d`, bit `0x80` of `+0x60` and `+0x5e`, and draws (`0x0804a850`, `0x08092f48`). When it is set: inside a submenu (`+0x64` non-zero) it goes back a level (`0x08059430`) with no save; at the top level it hides the menu object (`0x080a82d4`), clears bit `0x80`, runs `0x08052210`, clears `+0x5d`, then calls `0x08051090` (the save, unless `+0xaf` is set) and redraws (`0x0809804c`).
- Its on-screen name: the manual's long MENU press, "application menu / back" (the encoder's long press is described the same way). That key id `0x0a` is MENU and not the encoder push is a guess (medium); both are the same action in the manual.
- Settings: opening and leaving the menu with nothing touched changes no setting (medium: `0x08052210` is not traced; it runs on every menu exit). The save writes the live settings, as in save-trigger §3, once.

## 2. The power-off's end (B1)
- After the two saves, `0x0805624c` calls `0x08060370` (sends `+QGNSSRD` to the GNSS module, with a delay), draws "POWER OFF" (or "...ERROR..."), then `0x0806d21c(2)` and 1000 ms (`0x080203b4`), and returns to the key handler, which returns to the main loop.
- `0x0806d21c` drives a 16-bit I2C port expander (state at `0x24000b20`, bus handle `0x240020a4`, write `0x0806d9c4`): arg 1 sets output bit 3, arg 2 clears it, arg 0 clears the high byte. Main's start (`0x0809566e`) calls it with 0 then 1; arg 2 is also used at `0x0802fd6c`, `0x08051b52`, `0x080526ba`, `0x08052714`, `0x0806d27e`, `0x0806d330`, `0x0806d3c6`, so bit 3 is unlikely to be a power hold (medium). What cuts the power is not found in code; guess: hardware, on the power key's release.
- No low-power entry in the code (high): every `wfi`/`wfe` in the listing (10) sits in literal data; `PWR` (`0x58024800`) is written only at `+0x0` (CR1) and `+0xc` (CR3), read at `+0x18`, never `CPUCR` (`+0x10`), so no Standby or Stop. `DBGMCU` (`0x5C001000`) is touched once, at `0x080956a0` in main: `+0x54` (`APB4FZ1`) bit 18, IWDG1 frozen while the core is halted. `DBGMCU_CR` is never written. `RCC` has 231 literal uses (clock set-up), not traced one by one.
- Timers: B2 (`0x08056728`, from `0x08059cf2`, a value at `0x24033ffc`) is the only other way into the power-off routine; no table points at it. An auto power-off or idle timer, if the stock has one, would have to go through `0x08059cf2`, which is not traced.
- The 02:28 observation: Stop or Standby with the rail kept does not fit (no code enters them). Guesses, none settled: the MCU had lost power and the 3.19 V came from elsewhere (many ST-Link V2 clones report a fixed target voltage; or a battery-side rail that does not feed the MCU); or the MCU was held in reset. Next time, a meter on the MCU's 3V3 at the header settles it.

## 3. Calibration ids to RAM addresses
- Not done: the budget ran out.

## 4. The action to ask the owner for, and the runner row
- Ask for A1: with the radio on and the runner polling, long-press MENU to open the menu, touch nothing, long-press MENU again to leave it. One save, the radio keeps running. If the menu does not open on MENU, the encoder's long press does the same. B1 (normal power-off) stays the fallback.
- How long the RAM copy stays readable: A1, as long as the radio stays on (the copy is only rewritten by the next save). B1, from the end of the second save: the GNSS call, the draw and at least 1 s more, then possibly none (power cut time unknown).
- What the polling row must catch: the store byte and the copy's header (save-trigger §4), reading memory without halting the core (a halt during the chip write could stall the I2C transfer; IWDG1 is frozen while halted, so a short halt does not reset it). Save the `0x49A`-byte copy once two reads match after the byte returns to `0x00`. For B1, be attached and polling before the key press, and treat "unable to connect" as the end, keeping the last good copy. Log every read with its UTC time.

## Next
- Item 3 (boot load's config id to RAM address map, addresses and ids only); trace `0x08052210` and the key-scan id for `0x0a` if the owner's menu test leaves doubt.
