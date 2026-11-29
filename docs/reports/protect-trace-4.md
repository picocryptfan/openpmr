# protect-trace-4: a held PTT after the stock's TX timer, and the per-band trims

Job of 29 Nov 2026, branch `protect-trace-4`, docs only. Read with `tools/stock-ana.sh` and a listing kept outside every repository (deleted at the end) on the SWD backup's app. `ts` = `0x2405d3a0`. Brief: `docs/briefs/protect-trace-4.md`.

## 1. TX timer with PTT held: back to receive, no re-key while held
- Keying routine `0x0804781c`, every pass: `ts+0xb0` is a TX request (set by `0x080460e0`), `ts+0xb2` an unkey request, `ts+0xaf` the TX state. It keys (`0x080473e8(1,0)`) only while the request is set and the radio is in receive; `0x080473e8(0,0)` goes back to receive (high for the branches, medium for the names).
- `0x0806d1d4` reads the PTT: 1 when PC2 or PG10 is low (high for the pins, medium that both are PTT inputs).
- In TX: PTT held, the radio stays keyed unless `ts+0xb2` is set; PTT released, it goes back to receive 3 ticks later unless `0x240799f5` is set. That byte marks a TX keyed by software: `0x08094308` (5 callers) sets it and the request (high).
- The TX timer `0x080578f4` runs only in TX, with its setting `ts+0x5b6` at most 60 and the byte at `0x24017014` zero; it counts in `0x24033e08` (reset in receive). Past the limit it calls `0x08094370`: `0x080460f0` clears the request and sets `ts+0xb2`, then `0x240799f5` is cleared. The next pass calls `0x080473e8(0,0)` with the PTT still held: back to receive (high).
- Re-key: the request stays clear and nothing in the keying routine reads the PTT to set it, so a held PTT does not key again (high for this routine, medium overall: another path could set the request). `0x080460e0` has 9 callers (`0x08037564`, `0x0803a27c`, `0x0804c12e`, `0x080503ea`, `0x08053fa6`, `0x0809431e`, `0x080951d2`, `0x0809528a`, `0x0809529e`); which one is the PTT press, and so whether a release and press is needed, is not read.
- Warning: after the unkey a branch on `0x2405e1ec+1` == 1 goes to `0x0805798c` (not read); `0x08072c02` only calls `0x08073b14` (not read). Low for any warning.
- tx-protect: matches (a held PTT does not key again; release first). No change needed.

## 2. Ids 45-55, 496-498, 499-509, 527-531
- Screen: not found. No code loads the forward trims' address directly; both tables are reached from the base `0x24017014` (over 20 load sites). Out of calls.
- Bands, assuming the trims use the stock's frequency-to-band index (`eeprom-import.md`; low-medium):
  - SWR: 45 index 0 (no band in the table read), 46 160 m, 47 80 m, 48 60 m, 49 40 m, 50 30 m, 51 20 m, 52 17 m, 53 15 m, 54 12 m, 55 10 m, 496 6 m, 497 74-118 MHz, 498 118-230 MHz.
  - Forward: 499-509 as 45-55, 527 6 m, 528 74-118 MHz, 529 118-230 MHz, 530 400-520 MHz, 531 index 15 (not in the table read).
- Also: a non-zero byte at `0x24017014` stops the TX timer counting (high for the test, unknown what sets it).

## Commits and checks
- `514a497`: this report. The next commit: `docs/stock-firmware.md` § 3, a paragraph after protect-trace-3's. Docs only, so the check below holds for both.
- Checks: `make -s -C firmware check test` on base `36afd45` plus these docs (docs only): exit 0. 9 of 10 calls. No device, no build, no fork.
- Next: read `0x080460e0`'s callers for the PTT press (release needed or not), `0x0805798c`/`0x08073b14` for a warning, and the setup screen that writes ids 45-55/499-509 (search the descriptor table's users near `0x080e71e4`).
