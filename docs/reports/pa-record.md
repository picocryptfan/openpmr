# pa-record: the supply voltage in the last key-up record (16 Dec 2026)

`docs/reports/power-watts.md` §5 job 4 (pa-safety job 3). Branch `pa-record`, stacked on PR #30 (`meter-users`).

## What changed (commit 7a1b6a9e)
- `meters_txlast_t` is now "TXL3", 17 read words (was "TXL2", 15). Word 15 `supply`: the receive supply just before the key-up (low 16) and the keyed mean (high 16), in 10 mV, 0 when not read. Word 16 `supply_lo`: the lowest keyed read (low 16) and the keyed reads counted (high 16, held at 65535). Four new words after `start_ms` are not read: the receive and keyed sums and counts.
- `meters_txlast_supply(r, v_10mv)`: called once per battery read (every 80 ms), keyed or not. Unkeyed, it keeps the receive mean: a plain mean of the first 16 reads, then a running one that takes 1/16 of each new read (about 1.3 s). At the key-up the mean goes into the record before the wipe; the wipe also restarts the receive mean. Keyed, it keeps the mean and the low of the reads. Reads over 65535 are held at 65535.
- `meters_t` gains `bat_last` (the last single count) and `bat_reads`; the glue (`Pmr171Meters_Tick`) feeds each new read, converted with `meters_battery_10mv` and the VOLTMETER calibration, to `pmr171_txlast`. The 32-read average and `pwmt.voltage` are unchanged.
- `run.py diag`: reads 17 words when the symbol holds them, else 15 (an image before this, as the dial does); a TXL3 magic in a 15-word read or an older one in a 17-word read is refused as a wrong magic. New line, TXL3 only: `last key-up supply: receive before the key-up 13.80 V, keyed mean 13.20 V, keyed low 13.10 V (12 reads); drop 0.60 V mean, 0.70 V at the low`; with no keyed read: `...; no keyed read`. TXL2 and TXL1 records read as before, with no supply line.

## Choices (mine; none set by the brief)
- Single reads, not the 32-read average: the average takes 2.56 s and would mix receive and keyed reads in a short key-up.
- Both the keyed mean and the keyed low: on a steady carrier the mean is the keyed level; in SSB the low is nearest the peak draw. Neither is tied to the forward peak.
- The receive figure is a 16-read running mean, so one noisy read (12.8 mV a count) moves it little.

## Not known (what would settle it)
- Order on the key-up and unkey ticks: `Pmr171Meters_Tick` runs before the TX protection's tick (`pmr171_meters_glue.h`), and the record's keyed state follows the TX protection's `keyed`. So a read on the key-up's own tick counts as receive, and one on the unkey's own tick as keyed. Whether the PA draws on those ticks is not known: a key-up read on the radio, with the mean and low compared, would show it.
- Whether a single read is quiet enough for the drop: not measured. A receive-only diag read with the receive mean and the 32-read average side by side would show the spread.

## Tests (on 7a1b6a9e)
- `firmware/build/test_meters`: 0 failures. New `test_txlast_supply`: the receive mean before the key-up, the keyed mean, low and count, receive reads after the unkey leave the record alone, old receive reads fade, the next key-up starts fresh, the 16-bit hold, and `bat_last`/`bat_reads`. Against the base `meters.c`/`meters.h` it does not compile (27 error lines).
- `tools/swd/test_run.py -k 'txlast or diag'`: 25 passed. New `test_diag_txlast_supply` (TXL3, the line, the drop, no keyed read, a TXL2 magic in a 17-word symbol refused); `test_diag_txlast` keeps its TXL2 record (now a 15-word read) and checks there is no supply line. Against the base `run.py`: the new test fails (1 failed, 1 passed).
- Full host suite not run (the merge-check queue runs it).

## Flash bytes added
- `meters.c` at -Os for the M7, standalone: +128 bytes of code (`meters_txlast_supply` 100, `meters_txlast_key` +20, `meters_feed_adc1` +8).
- `pmr171_txlast` has a non-zero initializer, so it sits in `.data`: 64 to 88 bytes, +24 bytes of flash for its initial copy.
- The glue's change to `Pmr171Meters_Tick`: not measured (no base build to compare).

## Build
- `tools/build-uhsdr.sh firmware-pmr171` on 7a1b6a9e: `firmware-pmr171 rc=0 171s warnings=36 errors=0`, flash guard 59 checks 0 failed, then **layout FAIL: 65456 B free in bank 1 (image ends at 0x080f0050), under 65536**: 80 bytes short of the floor. The base's free bytes were not measured, so how much of the shortfall is this branch's is not known; bank 1 was already tight before PR #64.
- My call's 590 s `timeout` cut the script off after those lines (exit 124), so the checks after the nor and legacy negative tests are not known to have run.

## Docs made out of date
- `docs/reports/power-watts.md` §5 job 4 is done by this branch once merged. `run.py`'s own help for diag names no record words, so nothing there changes.

## Next
- Coordinator: merge #30 and #64 (bank 1 room), then rebuild this branch: the layout check must pass before merge. Then this PR. Radio (receive only, then a key-up with the owner there): `run.py diag` after a key-up shows the supply line.
