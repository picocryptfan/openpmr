# save-trigger: what makes the stock run its bulk save

Job of 30 Nov 2026 02:25 UTC, Opus high, branch `save-trigger` from `f778aca`. Read only: no device calls, no code changes. Image: the SWD backup's app (`tools/stock-ana.sh`, `STOCK_ANA_DIR=~/Work/pmr171-ana-save-trigger`, kept for item 5). Calls are from a full linear listing (`bl` sites and data words), not from ana.py's callers, which lists false callers for the copy (large mis-split functions); the listing agrees with eeprom-guard-2: the copy `0x0806e200` has one call site, `0x0804a4d8` in the save.

## 1. Paths to the save `0x0804a440` (no data-word pointer to it or its two callers)
- A: `0x08051048` (save if the store byte is `0x00` or `0xFF`), called from:
  - A1 `0x080510a4` in `0x08051090` (save unless `+0x5d` or `+0xaf` of `0x2405D3A0` is set, then clears a dirty-style byte), called from `0x0805959e`, inside a handler that clears `+0x5d`, calls `0x0804a850` and sets `+0x5e` and `0x2400dd04+0x10`. Looks like a mode or menu exit (guess, medium); the on-screen name is not traced.
  - A2 `0x080564d0`, after a run of stores that reset values (`0x24017014+0x1b0..0x1b2`, `0x2405D3A0+0x5b5`, `+0x1e1`). **Changes settings first: not to be used.**
  - A3 `0x080562c4` in the power-off routine (path B).
- B: power-off routine `0x0805624c(arg)`: draws "POWER OFF"; with arg 1 it runs A then the save again directly (`0x080562c8`); with arg 0 it shows an error text and skips both. Then `0x0806d21c(2)` and a 1000 ms delay (`0x080203b4`), and returns. Callers:
  - B1 `0x0805636a` in `0x08056348`, a key handler reached only through two pointer tables (`0x080e8868`, `0x080e8a3c`): if a key-state check (`0x0804b9e4(3)`) is clear and `+0xaf` is 0, it calls B with arg 1. This is the power key's off action (high: it is the only owner path into B).
  - B2 `0x08056858` in `0x08056728` (called from `0x08059cf2`): an automatic shutdown on a value at `0x24033ffc` (guess: low battery). Not an owner action; not to be used.
- No pointer table holds the save, \`0x08051048\`, \`0x08051090\` or \`0x0805624c\`, so no CAT or timer table calls them directly; what reaches \`0x0805959e\` and \`0x08059cf2\` is not traced, so a CAT or timer path above them is not ruled out.

## 2. Does the radio keep running after the save
- A1: yes, the handler carries on (high).
- B1: the save, then `0x0806d21c(2)` and 1000 ms, then back to the key handler. What cuts the MCU's power after that is not traced (guess: `0x0806d21c(2)` or the caller releases a power hold). So at least about 1 s after the save ends, more than an SWD read of `0x49A` bytes needs, but only if the read is already waiting.

## 3. What each path writes
- The save itself (every path): copy chip bytes `0..0x499` to the RAM copy, write the current settings into that copy (store byte `0xAA`, through `0x08049e00`/`0x08049e1a`), then write back all `0x498` bytes from chip address 2 (`0x0806e234`), the whole store, changed or not, then the block writes at chip `0x1000`/`0x1800`/`0x2000` (`0x0806e25c`). It writes the radio's live settings; it changes nothing by itself. Calibration bytes in that range are rewritten with the same values.
- B runs the save twice in a row (A3 then `0x080562c8`), so two full rewrites. A2 changes values first (not to be used); B2 is not an owner action.

## 4. The one action to ask for
- Recommended: a normal power-off with the power key (B1), the way the radio is turned off every day, with the probe attached and a read-only runner already polling the store byte and the copy's header, saving the copy as soon as two reads match after the byte returns to `0x00`. Steps: radio on, settings as they are, runner started, then press the power key as usual to turn it off; nothing in a menu is touched. No setting changes.
- Better if its name is found: A1 keeps the MCU running and writes once. Next job: find what reaches `0x0805959e` (its handler and the on-screen menu name).
- Chip write time, from the write loop `0x0806e5d0`: pages aligned to the chip's page size (probe table `0x080eb2a4`, entry +6: 32 B for type 13, 64 for 15, 128 for 16-18, 256 for 19), one bus write and a 10 ms delay per page. The `0x498` bytes from address 2 take 37 pages (about 0.37 s) at 32 B, 19 (0.19 s) at 64, 10 (0.1 s) at 128, 5 at 256, plus the block writes; B doubles it. This unit's type is the byte at `0x2405D3A0+0x24D`, readable read-only.

## 5. Calibration values in RAM after boot
- Not done: the budget ran out.

## Next
- Trace the caller chain of `0x0805959e` to an on-screen name (A1), and what `0x0806d21c(2)` does (B1's power drop). Then item 5: the boot load's config id to RAM address map.
