# setup-trace-5: the flag that gates the stock's SWR trim, the AIR band table

Brief `docs/briefs/setup-trace-5.md`; docs only, static reading of the SWD backup's app (`tools/stock-ana.sh`, a listing and two scripts outside every repository, deleted). `ts` = `0x2405d3a0`. 29 Nov 2026. Base merged with master (1 commit, no conflicts).

## 1. `ts+0x143` is the tuner's state (high for the code read)
- Values: 0 bypassed, 1 switched in with a stored match for the band, 2 tuning. Per-band match words at `0x24036734`[band index `ts+0xab`]: bits 0-19 the 20 relay bits (`0x24036790`), bit 20 "match stored".
- Writers, all in the tuner code: `0x0805cef0` stores the relays as the band's match and sets 1; `0x0805d260` resets the relays and sets 0; `0x0805d29c` (reached from the command dispatcher `0x08057b28`: the TUNE key, medium) recalls a stored match and sets 1, else bypasses, clears the band's match and sets 2 (0 when byte 0 of the config struct `0x24017014` is 0, meaning not read); `0x0805d81e` (a tune step) sets 1 when the measured SWR is at most 1.05 x the config word at +0x262 (id 303 by the struct's rule; that it is VSWR-TUNER is a guess from the menu row, medium), else clears the match and sets 2.
- Readers: the SWR routine `0x08046868` (the trim gate); `0x08050d00` the tuner icon (grey `0x808080` unless matched and state 1, as the manual's green/grey T); `0x08051942`, `0x08051d3e`, `0x08052fb8` (packs it into a status byte with `ts+0x59f`), `0x08056d80`: not read further (low).
- Not a menu setting or a config id. The write at `0x08051108` is another struct (`0x2403402c`). Start-up value not read; with no writer outside the tuner code, it is 0 until a tune or a recall (medium). Whether the band matches are saved: not read.
- So the stock trims the SWR (downward only) only while its tuner is switched in with a match for the band, in TX: the trim is the tuner path's correction. Bypassed or tuning, the trip sees the untrimmed SWR.

## 2. AIR band table: not read (low)
- The region table `0x080e619c` is 5 pairs (RAM pointer, name pointer), not 5 pointers: RAM lists at `0x240004c0`, `0x24000478`, `0x24000430`, ... 0x48 bytes apart, so each list holds 18 words (pointers or starts), not 17 x (start, size, name). The AIR entry and the data copy's source were not reached.

## 3. setup-trace-4's item 4: not done (budget)

## Our trip and the trim
- Keep the trip on the untrimmed SWR, as tx-cal-import does: our firmware does not drive the tuner, so the stock's state is always 0 there. When ours drives the tuner, apply the band's trim only while the tuner is switched in with a stored match, in TX. tx-cal-import's meter applies the trim in every state: it differs from the stock (the coordinator's call, not changed here).

## Docs changed
- `docs/stock-firmware.md` tuner bullet: the state byte, the tune and recall rules, the trim gate. `docs/reports/setup-trace.md` row 45: the trim applies only with the tuner switched in and matched, in TX.

## Commits and checks
- Docs commit `c2cade9` (after merge of master). `make -s -C firmware check test` on `c2cade9`: exit 0, oproto 0 failed; si5351 and flash store skipped (no `uhsdr/`). 15 of 16 calls. No device, build or fork.

## Next
- The AIR list: read the 18-word layout at `0x24000430` and the reset handler's data copy; then item 4's addresses.
