# keys: the front panel's keys, encoder and power button traced and read by our firmware

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 04:05 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 8 (`docs/roadmap.md`), release 0.1 (boots, reads its keys).

## Why

Release 0.1 needs our firmware to read the radio's keys. board-io found six direct key pins, four expander input bits, three pins polled with tick counters, a group of pins (PC9-PC12, PH9) switched between input and output like a key matrix, and an encoder candidate on EXTI (PB5 with PB4) rather than a timer. The manual's keys (BAND, MODE, MENU, the D-pad, 0-9 and the rest) aren't tied to any input yet. An SWD read with keys held would settle names fastest, but no device hours are set, so this job gets as far as the stock image allows and leaves a short list for that read.

## Read only

- `docs/hardware-reference.md`: search "Keys", "Interrupt inputs", "Encoder"; read those ranges only. `docs/pin-map.md` § TX-side pins and the rows for the pins named above.
- `docs/reports/board-io.md` § Keys, encoder, power button and § Next; `docs/reports/expander-bus.md` (reading expander 0 and 3 inputs); `docs/stock-firmware.md` (search "key", "long", "encoder": the manual's key list and press times).
- `firmware/expander/`, `firmware/test/` for the module and test style.
- Fork, branch `pmr171`: UHSDR's button and encoder layer (find `UiDriver_KeyboardProcessOldClicks` or the button table in `drivers/ui/`, and the encoder code in `drivers/ui/encoder/`), `drivers/pmr171/pmr171_full_pins.h`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- Our full image reads no key: unset key and paddle pins read as released (full-pins). UHSDR's encoders expect timers in encoder mode, which this board doesn't use.

## What to change

Worktree `~/Work/pmr171-wt/keys`, branch `keys` here, the fork at its `uhsdr/` on branch `keys` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence per fact ("unknown" is an answer): the scan at `0x0808f2a0` (matrix rows and columns, drive levels, scan rate, debounce); the six-key table's use; the polling function `0x0806dcfc` (which of PC8, PB2, PG9 is the power button, hold times); the encoder (pins, edges, direction, steps per detent, its push switch); the key-event codes and, by following each to the handler it triggers (opens the menu, changes mode, steps the band, types a digit), the manual key it most likely is. Short and long press times.
2. `firmware/keys/`: portable C11: a matrix scanner over pin hooks with debounce, short and long press; a quadrature decoder fed from edge interrupts; a key map table from item 1 with a confidence per entry. Host tests: debounce, ghosting rules if the matrix has no diodes, long press, the decoder's direction and count at fast and slow turns, missed-edge recovery.
3. Fork, under `PMR171_BOARD`: the scanner and decoder wired to the pins from item 1, feeding UHSDR's button ids and its encoder counts (the main tuning encoder first; others if the board has them). Matrix lines driven only in the scan hooks; the pin check's allow-list gains exactly the pins item 1 backs, and none on the TX-side list. The power button only if item 1 is sure of it; otherwise left alone and listed. Upstream targets unchanged.
4. `docs/hardware-reference.md` and `docs/pin-map.md`: the key, matrix, encoder and power-button facts, in our own words, and a short list for the SWD read with keys held (what each held key should show).

## Leave alone

No device, no `openocd`, no flashing. PTT and the paddle inputs (TX side, a later job): leave them reading as released. USB and Bluetooth keyboards (later). `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than now; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin keys` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/keys.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, and at least every 10 calls while tracing, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/keys.md` (at most 80 lines): commits in both repositories, the key map with confidence, the matrix, encoder and power button, what the fork reads now, the list for the SWD read, Next.

## After

The coordinator merges `keys`, then the next item in `STATUS.md` § Pick up here.
