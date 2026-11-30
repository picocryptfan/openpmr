# watch-row report

Branch `watch-row`, from master 64b29b6. Code aa3365d, docs b0815aa (device-runs), this report after. Tests ran on b0815aa (code as at aa3365d): `tools/swd` 103 passed (97 before, 6 new), `pmr171` 32 passed, `run.py watch --help` with no openocd on PATH exits 0. No device calls.

## What the row does
- `watch --set keys|encoder|bt [--cap S] [--settle S] [--events N]`, read only: `init`, one Tcl loop, `shutdown`. The loop uses `read_memory` only (no halt, reset or register read); `check_ops` holds each set's loop to its own text with only the folder, the cap and the settle free, and refuses everything in `BAD` plus a `halt` spliced into or after the loop.
- Sets: `keys` the key map `0x2405D988`, `EXTI_CPUPR1` and the `IDR` of PB, PC, PD, PE, PG, PH, PI (low 16 bits); `encoder` `GPIOD_IDR`; `bt` `0x2405D7FA`, `0x2405D404` bit 6, `0x2405D942`, `0x24000B20`, `0x24000B28` and the 64-byte buffer at `0x30007420`.
- The loop polls with no sleep until the cap (default 120 s, 1-600), echoes each pass that differs from the last with openocd's clock, a `wr-go` line at the end of the baseline (default 5 s; run.py prints "act now"), and a tick every 250 ms. After `--events N` events run.py leaves a stop file the loop checks at each tick.
- Bits that change in the baseline are noisy and left out. An event is a set of bits leaving the baseline and coming back; activity closer than a gap is one event (defaults I chose: keys 300 ms, encoder 700 ms, bt 300 ms), so the steps of one turn are one event. Events print in order, packed several to a line (n, start after "act now", length, bits), so 22 key holds fit the 20-line limit. `encoder` adds the stock's count per event (its rule at each A edge) and skipped states.
- `bt`: stdout and the record get only the module's upper-case words and when they appeared, with changed-byte counts. A known word (`QV`, `BAUD`, `NAMA`, `MICVL`, `OK`, `CONNECTED`, `DISCONNECT`) counts unless it follows `:` or `=`; another word (2-12 letters) only at the start of a message and not made of hex letters alone. Others are counted as withheld. The record's pass lines say "(buffer withheld)". The raw buffer goes to `<record>-bt-raw.bin` (mode 600; per change an 8-byte little-endian ms time, then 64 bytes) in the runs folder.
- The keys row's failure now adds a line pointing to `watch --set keys`.

## Exits
0 ran to the cap or to `--events`; 2 refused (guards, set, cap, settle, events, or a non-watch row given `--set`, `--settle` or `--events`); 3 the link dropped mid-run (a `wr-fail` line, no end line, or the process timeout at cap + 60 s), with the events so far summarised and the log kept; 4 no event after the baseline (for `bt`, no word either). 1 stays for openocd missing or a loop that never started.

## Poll rate (a guess until a device run)
Each `read_memory` is one ST-Link V2 transfer, about 1-2 ms. Guess: `keys` (9 reads) 40-80 passes a second, `encoder` (1 read) 300-600, `bt` (6 reads) 60-120. The summary prints the measured rate. At the lower end a fast knob turn skips states: the summary counts them; turn slowly.

## What the stand-in can't test
- The loop runs in jimsh, not OpenOCD's Tcl: `file exists` and the `read_memory` return format (`0x..` per value) are as jimsh and OpenOCD 0.12's docs have them, not seen on this openocd. If `file exists` is missing the loop runs to the cap; run.py kills openocd 5 s after the Nth event (read only, so the target is untouched).
- The stand-in prints the whole loop's output at its end, so the "act now" timing and the stop file are not tested live; `--events` is tested by the summary's cut.
- Real noise: a word that drifts after the baseline shows as events; a longer `--settle` helps.
- The token filter cannot tell an upper-case name sent alone at the start of a message from a module word; none seen in the bt-modes trace. The buffer is a ring: a word re-sent in the same place is not seen as new.
- The record keeps the first 4000 pass and tick lines; the count of the rest is noted.

## Tests added (`tools/swd/test_run.py`)
Two holds in order with a bit toggling in the baseline left out, and `--events 1`; encoder counts -4 and +4 in order; the bt filter (no name, MAC or hex word on stdout or in the record, raw file mode 600); `check_ops` refusing halts for each set; the cap, no event (exit 4) and refusals; the link dropping (exit 3, log kept).

## Docs
`docs/device-runs.md`: the row in the rows table; session steps 14-38 now two watch steps (keys `--events 22 --cap 150`, encoder), and step 40 for bt-modes checks 1-5. No other doc is out of date that I know of.

## Next
The coordinator merges (master has moved on since 64b29b6; not merged here), then runs `watch --set keys` with the owner.
