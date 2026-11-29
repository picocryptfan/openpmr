# protect-trace-3: the stock's SWR averaging, the per-band trims and the TX timer with PTT held

Job of 29 Nov 2026, branch `protect-trace-3`, docs only. Read with `tools/stock-ana.sh` and a listing kept outside every repository (deleted at the end) on the SWD backup's app; addresses are the stock's. `swrm` = `0x24016fc0`, `ts` = `0x2405d3a0`. Brief: `docs/briefs/protect-trace-3.md`.

## 1. SWR averaging: the trip takes about 1.5 s
- The main handler `0x08059c44` waits for its tick timer (`0x0805961c(5, sysclock, 1)`: one tick), then calls `0x08059b48` on every tick, before its 7-state switch; that calls the SWR routine `0x08046638` each time, unconditionally (high).
- `0x08046638`: while the count `swrm+0x2a` is 4 or less it adds one forward (ADC3 1) and one reflected (ADC3 2) reading to `swrm+0`/`+4` and returns; at 5 it divides both by 5, works out the SWR (`swrm+0x20`), runs the trip count and clears the sums and count (high). So one result per 6 ticks.
- Trip: 25 results x 6 ticks x 10 ms = about 1.5 s, longer only when a loop pass runs over a tick (high for 6 and 25, medium for the 10 ms tick: UHSDR's sysclock is 100 Hz, the stock's timer set-up not read).
- `swrm+0x24` is not a pass count: it is the SWR bar's smoothed value (0.25 new, 0.75 old, restarted when below 1; times 4 for the bar), made in the TX meter handler `0x0804eeb0` and cleared in receive. It does not feed the trip (high). protect-trace-2's 70-80 ms per result was the display meter's rate, not the trip's.
- tx-protect: counts 25 results, as the stock, so it matches only if the fork makes a result about every 60 ms. Recommend stating the limit as time (about 1.5 s) or checking the fork's result rate when the glue goes in. For tuning through an ATU, 1.5 s is the stock's reference.

## 2. Per-band SWR and forward power trims
- Descriptor table (24-byte entries: type word, id, address, default, min, max) near `0x080e71e4` (high).
- SWR trims, u16 at `0x24017014+0xc+2*band`: ids 45-55 then 496-498 (14 bands), default 100, range 0-200; SWR x value/100 (high).
- Forward trims, u16 at `0x24017278+2*band` (index 0x130 + band): ids 499-509 then 527-531 (16 bands), default 40, range 0-200; forward W x (1 + (value - 100)/100), so the default reads 0.4 x (high for ids, defaults, ranges; medium for which band each id is). Ids 510-511 (default 50, range 0-250) follow at `0x2401729a`: not traced.
- Menu or calibration screen: not found (not searched: out of calls). These ids are among the setup-screen ids eeprom-import left open (45-59, 478-588).
- tx-protect and the glue pass x1. The forward trims are per-unit calibration: carry them through the EEPROM import (ids above) before trusting forward power.

## 3. TX timer with PTT held
- `0x080578f4` unkeys through `0x08094370`, which calls `0x080460f0` and `0x0803a2c0` and clears byte `0x240799f5`; the keying path reads that byte (`0x08047908`, after `0x0806d1d4`) and `0x08094318` writes it (high for the stores, low for the meaning: a keyed or TX-request flag).
- Whether a held PTT keys again: not settled (out of calls). tx-protect: a held PTT does not key again after the timer (released first); keep it until the stock is known. No warning before the unkey (medium, as protect-trace); `0x08072c02` after it, not read.

## Commits and checks
- `b30d152`: this report and `docs/stock-firmware.md` § 3 (a paragraph after the TX protection table). Checks on `b30d152`: `make -s -C firmware check test` exit 0. 15 of 16 calls. No device, no build, no fork. Next: a short job (about 8 calls) for the PTT path past `0x08047908` (does a held PTT re-key after the TOT clears `0x240799f5`) and the screen that sets ids 45-55 and 499-509.
