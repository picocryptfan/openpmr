# protect-trace-2: where the stock's SWR latch clears, how often SWR results come, per-band trims, TX timer

Job of 29 Nov 2026, branch `protect-trace-2`, docs only. Read with `tools/stock-ana.sh` (and a listing kept outside every repository, deleted at the end) on the SWD backup's app; addresses are the stock's. `swrm` = `0x24016fc0`, `ts` = `0x2405d3a0`. Brief: `docs/briefs/protect-trace-2.md`.

## 1. The high-SWR latch (`swrm+0x3d`)
- Stores to it: two in the whole image (base-register search; a store through another pointer would be missed, medium-high). The trip sets it to 1 (`0x08046a00`, right after the PA bias and TX enables go off), then calls `0x080516c4`, which redraws the status text: `0x08051728` picks the latch's text and sets the redraw flag `ts+0x1ec` (high). So the text comes from the latch directly; the `ts+0x5d` link in protect-trace was a guess (medium).
- The one clear: the TX-meter handler `0x0804eeb0`, on its receive branch (`ts+0xaf` not 1). It also zeroes the meter's other fields (`+0`, `+4`, `+0x24`, `+0x10`/`+0x14` to -1). It runs from the main handler's state 0 (`0x08059c44`, switch at `0x08059c84`, call at `0x08059cc0`, gated on `ts+0x5d` and `ts+0x146` both 0). So the latch clears at the first meter pass after the radio unkeys, within about one main-handler cycle (high for the code, medium for the timing).
- Not cleared by a timer, menu, mode or band change: no other store found (medium-high).
- While set and keyed: the meter handler skips its work (`0x0804eef2`), so no new SWR results; the keyed path `0x08048bc2` (when `ts+0x5cf` > 1 and the band check `0x0804ee70` is false) sets the PA bias and TX enables off again on each pass (high for the code; `ts+0x5cf`'s meaning not traced).
- TX again: nothing on the keying path reads the latch (the only reads are the three above), and it clears as soon as the radio is in receive, so the next key-up keys normally (high). In practice: hold PTT and the output stays off; release it and the next press transmits.
- tx-protect: unkeys on the trip and holds until PTT is released. Same release point as the stock (the stock's PTT release is its unkey); the unkey is our improvement. No change needed.

## 2. SWR result rate while keyed
- What starts it: the main loop, not a timer interrupt or the ADC's DMA. The main handler `0x08059c44` waits on a 10 ms tick timer (`0x0805961c(5, sysclock 0x24033e48, 1)`, UHSDR's `UiDriver_TimerExpireAndRewind` shape) and steps a 7-state switch (`0x24033ffb`, cases 0-6); the TX meter is state 0 (high for the switch, medium for the tick: UHSDR's sysclock is 100 Hz).
- Period: so the TX meter runs at most once per 7-8 ticks, about 70-80 ms, slower when the loop is busy (medium). UHSDR's own state 0 has a further 40 ms timer, and its SWR is an average of 5 calls (`SWR_SAMPLES_CNT`); in the stock, whether each meter pass makes a new result (`swrm+0x20`) or only every few is not settled (the handler smooths with 0.25/0.75 weights and compares `swrm+0x24` with 1 and 4, meaning not traced).
- So 25 results in a row is at least about 2 s (one result per pass) and up to about 10 s (five per result) (low for which).
- tx-protect counts results, not time, so it matches the stock whatever the rate is, as long as our meter makes results no faster than the stock's. Check the fork's rate when the glue goes in (brief: Next).

## 3. Per-band SWR and forward power trims
Not done: out of calls. Still open from protect-trace: the ids of the per-band words at `0x24017014+0xc` and index 0x130, their defaults and ranges, and the screen that sets them.

## 4. TX timer after it unkeys
Not done: out of calls. Still open: whether a held PTT keys again, and whether a warning comes first (protect-trace found none, medium).

## Commits and checks
- `a2219aa`: this report and `docs/stock-firmware.md` § 3 (the VSWR-THRESHOLD cell). Checks on `a2219aa`: `make -s -C firmware check test` exit 0, every suite 0 failures; si5351 and flash store skipped (no `uhsdr/` in the worktree), as on the base. 16 of 18 calls. No device, no build, no fork.

Next: a short trace job (about 12 calls) for items 3 and 4, and for the stock's SWR averaging (`swrm+0x24`) to make item 2 one number.
