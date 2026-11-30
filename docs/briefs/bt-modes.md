# bt-modes: what each of the stock's two Bluetooth entries does, so our firmware keeps both

Agent: pmr171-dev, Opus high (reading the stock's code). Call budget 24, hard: about 16 for reading, the last 8 for the report. Written 30 Nov 2026 03:20 UTC by the coordinator. Trace lane, read only.

## Why

The owner (30 Nov 2026) sees two `PMR-171-BT` entries in a phone's scan: one looks like a headset, the other asks for a pairing code and "A code never works". They want "us to figure out the Bluetooth thing later in case we are loosing functionality". A PC scan at 02:46 UTC saw one BLE entry advertising service `FFE0`, paired with no code. `uart-trace` (`docs/reports/uart-trace.md` § Bluetooth) read the set-up strings: two module families, `FFF0`/`FFF1`/`FFF2` for one of them, audio as analog through the module.

## Read only

- `docs/reports/uart-trace.md` § Bluetooth and § What our firmware needs; `docs/hardware-reference.md`, the Bluetooth bullet (search `Bluetooth from a phone`); `docs/coverage.md` rows with "Bluetooth"; `docs/protocol.md` § links (the SPP row).
- The stock analysis: reuse `~/Work/pmr171-ana-save-trigger` (its image copy, cache and `listing.txt`; now yours alone). Use the full listing for callers.

## What to do

1. Which family this unit's module is: the stock's probe flow at `0x0805DF88` (which answer picks which family) and which family advertises `FFE0` (a guess unless the code settles it). Name the RAM flag or state that records the family, as an address only, so a later read-only runner row can check it on this unit.
2. Each entry, for that family and the other: what it is (classic SPP, classic audio such as hands-free or A2DP, BLE), what the stock sends and takes over it (CAT `A5` frames, the PTT frames `04 00 00`/`04 00 01`, audio), and which app or use it serves. Say why a pairing code fails: no PIN command in the set-up means the module's own default; give the default if the code or the module family's public command set shows it.
3. The audio path: which pins or codec inputs and outputs the module's analog audio uses, what switches it in (pins, codec registers, a menu setting), and whether received audio goes out to a phone and a phone's mic comes in to transmit. Every TX path you find goes through our TX policy in our firmware: say where it would key.
4. Menu settings that touch Bluetooth (on/off, volume, mic level), by their on-screen names (`docs/stock-firmware.md` by section).
5. A list for our firmware: what to set at boot per family, what each entry must carry, and the device checks that would confirm each point with the owner's phone (read-only runner reads of the UART buffer at `0x30007420` and the family flag while the owner pairs; no TX, no serial port opened).
6. Report `docs/reports/bt-modes.md` (at most 60 lines), in your own words with addresses, no byte dumps, each point marked high, medium or guess.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No code changes. Nothing from this unit's stores, and no MAC addresses.

## Done when

The report is pushed on branch `bt-modes` (a worktree `~/Work/pmr171-wt/bt-modes` from `origin/master`). Hand back at most 10 lines.

## After

The coordinator adds the list to the roadmap's Bluetooth items and runs the device checks with the owner.
