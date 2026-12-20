# txlast-raw: the detectors' counts in the last key-up's record

Issue #15, for Aram's bench (the group, 19 Dec 2026 05:05 UTC): a fixed 22-25 mW reflected reading into a good dummy load. The bench needs the forward and reflected detectors' counts before the meter turns them into watts. Branch `txlast-raw`. No radio was used.

## What changed (fe7a5f28)

The last key-up's record `pmr171_txlast` (`meters_txlast_t`, `firmware/meters/meters.h`) grows from 15 read words to 20, and its magic goes from "TXL2" (0x54584C32) to "TXL3" (0x54584C33). Words 0-14 stay where they were.

| Word | Field | What it holds (forward low 16 bits, reflected high 16) |
|---|---|---|
| 15 | `rest` | the last result taken unkeyed, before this key-up; 0 when none came |
| 16 | `first` | the key-up's first result |
| 17 | `steady` | the mean of the key-up's last 8 results, fewer in a short key-up |
| 18 | `info` | bits 0-7: the power step at the first result; 8-15: results in `steady`; 16-31: results keyed (at most 65535) |
| 19 | `now` | the latest result, keyed or not: the live rest level between key-ups |

A "result" is one meter average: 5 ADC reads of each detector (`METERS_PWR_SAMPLES`), the same averages the watts and SWR come from (`meters_power_t.fwd_count`, `rev_count`), before any floor, trim or scale. The step is the same one word 7 holds (`PMR171_POWER_STEPS - ts.power_level`). Word 7 is the step at the forward peak, word 18 the step at the first result.

Why 8 results for `steady` (`METERS_TXL_STEADY`): it averages 40 reads, which smooths read-to-read noise, and it covers only the end of the key-up, so the rise drops out of a key-up longer than 8 results. The time one result takes is not known: the glue reads once per pass of the UI driver's main loop (`ui_driver.c` calls `RadioManagement_UpdatePowerAndVSWR`), and that loop's period was not measured. Word 18 shows how many results the key-up had, so a reading taken from a key-up of 8 results or fewer, which still holds the rise, can be spotted.

`rest` is taken only from results the glue reads while not in TX (`ts.txrx_mode`) and while the record is not keyed, so a result from the key-up's first moments can't land in it.

## Where the counts are, for an SWD read

- `pmr171_txlast` words 15-19: a global, `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_meters_glue.c:21`; the fields are at `firmware/meters/meters.h:131-135`. Read 20 words at the symbol's address (`mdw ADDR 20`).
- The single reads before averaging: locals `fwd` and `rev` in `Pmr171Meters_UpdatePowerAndVSWR`, `pmr171_meters_glue.c:70-71`. They are not readable over SWD.
- The running sums: `fwd_sum`, `rev_sum` and `pwr_n` (`meters.h:156`) in the file-static `meters` (`pmr171_meters_glue.c:19`), and the last average in `meters.pwr.fwd_count` and `rev_count` (`meters.h:65`). `meters` is a local symbol: `nm` gives its address, and the offsets come from the struct.

## Readers

- `tools/swd/run.py diag` reads 20 words from an image whose symbol holds them, and 15 from an older one. It prints one more line for a TXL3 image: "last key-up detector counts (5-read averages, forward/reflected): rest before the key-up F/R, first F/R, steady F/R (the last N of M results), now F/R; step S at the first result". With no key-up since start it prints the `now` counts on the "none since start" line, which is the unkeyed rest level for Aram's first test.
- `tools/swd/txrows.py` accepts TXL2 and TXL3; it reads only words 0-14.
- An older `run.py` checks the magic for TXL1 or TXL2 and prints "magic 0x54584c33, not 0x54584c32" for a TXL3 image, so the bench needs this `run.py`. The brief asked both to keep an older `run.py` reading the record and to bump the version field. The only version field is the magic, which an older `run.py` checks exactly, so both can't hold. I followed the brief's bump. The old words keep their offsets, so a raw `mdw` read of words 0-14 still means what it did.

## Tests

- `firmware/test/test_meters.c`, `test_txlast_raw`: a fake key-up gets two unkeyed results, then 12 keyed ones (a rise of 4, then 8 alternating 1000/1002 forward and 120/122 reflected, step 5 at the first and 6 after). The test checks rest 64/62, first 200/30, steady 1001/121 over 8 of 12 results, and step 5. It also checks steady over 3 of 3 after the third result, that an unkeyed result while the record is keyed leaves `rest` alone, and that `rest` moves on at the next key-up. On the base commit the test does not compile: 35 errors, since the fields and `meters_txlast_idle` are missing. On fe7a5f28: "meters: ok (0 failures)".
- `test_txlast`'s size check `sizeof r == (METERS_TXLAST_WORDS + 1) * 4` became `offsetof(meters_txlast_t, start_ms) == METERS_TXLAST_WORDS * 4`, since the record now holds unread state after `start_ms`. It still checks that the read words come first.
- `tools/swd/test_run.py`, new `test_diag_txlast_raw`; `pytest -k 'txlast or txrow or tx_row or diag'`: 55 passed on fe7a5f28.
- Firmware build `tools/build-uhsdr.sh firmware-pmr171` on fe7a5f28: rc=0, warnings=36, errors=0. The layout, legacy, EEPROM, NOR, pins and bool-order checks all passed. In `fw-i40h7-pmr171.elf`, `pmr171_txlast` is 0x9c bytes (39 words: 20 read, then `start_ms`, `rest_next`, `results` and the two 8-float rings), so `run.py diag` reads 20 words.
- No full host suite was run (the merge check runs it). Not tried on a radio.

## Next

The coordinator runs the merge check. Aram's bench reads words 15-19 with `run.py diag` after each key-up.
