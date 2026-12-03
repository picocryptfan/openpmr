# rx-bandsel: drive expander 2 bits 3-4 in receive as the stock does, so HF hears again

Agent: pmr171-dev, Opus high (the receive path's switching on the radio; a TX-side bit). Call budget 32, hard: about 5 for reading, 9 for the trace, 8 for the change and its test, the last 10 for the builds, checks and report. Written 3 Dec 2026 16:19 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

On image AA the radio hears no stations on HF: a flat noise floor at 14.074 MHz USB. `rx-deaf` (report: `git show origin/rx-deaf:docs/reports/rx-deaf.md`, 40 lines, read it whole) found one receive-time output that differs from the stock: expander 2 reads 0x1840 on ours at 14.132 MHz, while the stock's tune records show 0x1848 (bit 3 high) at 7.1, 70 and 145 MHz and 0x1850 (bit 4) at 435 and 1296. The stock's frequency set (`0x08046fd4`) calls the select routine `0x0806cfc4`. Ours has the allowance already (`expander_rx_band`, mask 0x0018 on expander 2, `firmware/expander/expander.h:15`) but no caller uses it. The coordinator's call: match the stock in receive.

## Start

Worktree `/home/user/Work/pmr171-wt/rx-bandsel`, branch `rx-bandsel` in main (local master f65c0bc9) and the fork (`uhsdr/`, local `pmr171` 4f130707). Read `docs/hardware-reference.md` 450-466 (expander 2's rows, variant B 3's 4-bit code) and `tools/stock-ana.sh`'s usage. Search, don't read whole files: `expander_rx_band`, `pmr171_rx_after_lo`, the board variant and model tables, our TX keying path's expander writes.

## What to do

1. **Trace `0x0806cfc4`** with `tools/stock-ana.sh` (callers, around): every caller (frequency set, key-up, unkey, mode or band change, start-up), the frequency edges for bit 3 and bit 4, variant B 3's 4-bit code on bits 1-4, and what the stock holds on these bits during TX and right after unkey. Say which variant this unit is and how it is known. Our own words only; no listing in the repository.
2. **The change.** In receive, after each frequency set (`pmr171_rx_after_lo` or wherever the band path applies), drive expander 2's bits as the stock's routine does for this model and variant, through `expander_rx_band`'s existing allowance: a table keyed by model id and board variant, never hard-coded to the PMR-171. At most one of bits 3 and 4 high on variant A; variant B 3's code as traced.
   - TX: our key-up and unkey must leave these bits where the stock has them during TX and after unkey. If the trace can't settle the TX state, our TX path keeps exactly what it does today (say what that is), and you say so in Next. No other TX-side bit changes.
3. **Host test** (extend `test_expander` or `test_rfpath`): the expander 2 output at 1.9, 7.1, 14.074, 28.5, 50.1, 70, 145, 174, 175, 435 and 1296 MHz in receive against the stock's records where they exist; never both bits high on variant A; every other TX-side bit unchanged; `simbus` keeps its check on TX-side moves.

## Leave alone

`set-hang`'s areas (`firmware/uiapps/`, `pmr171_uiapps_glue.c`, the panel draw path, `tools/panelsim/`). `parity-fix`'s (the clock tree in the fork's `main.c`, `firmware/spidma/spibus.h`, the 1 s notes, the tick, start-up and power-off waits). The protocol and `web/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/rb-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone.

## Checks

- Host tests by name; `make -s -C firmware check`. Skip `make test`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each. It waits for the shared lock (other jobs and a merge check share it); never start two. If one gives up on the lock, start it once more.
- `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free.
- Commit and push after each item, in both repositories where both change (`git push -q -u origin rx-bandsel` the first time in each).

## Report

`docs/reports/rx-bandsel.md`, at most 25 lines: the trace (callers, edges, variant, TX and unkey state), the change and its table, tests, both images' layout lines and bank 1 free, the SWD read that confirms it on the radio (`diag` at 14.074: expander 2 should read what), Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
