# encoder: the main tuning encoder wired, with PD4 allowed as an input only

Agent: pmr171-dev, Opus high. Call budget 35, hard: keep the last 8 for the checks and the report. Written 29 Nov 2026 14:37 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 8 (`docs/roadmap.md`), release 0.1.

## Why

keys (`docs/reports/keys.md`) found the main encoder, likely: A on PD4 (EXTI 4, both edges, pull-up), B on PD5, and at each A edge the stock compares the two. `firmware/keys/` has the quadrature decoder, tested. It isn't wired because PD4 is on the pin check's TX-side list as "other inputs with interrupts, use not traced". The coordinator's decision: PD4 may be set up as an input, exactly as the stock does, because an input can't key or switch anything; it stays on the TX-side list for every other use. PB5 and PI9 stay on the list as they are.

## Read only

- `docs/reports/keys.md` § Stock facts (the encoder), § For the coordinator; `docs/pin-map.md` § TX-side pins and rows PD4, PD5.
- `tools/check-pmr171-pins.py` (`TX_SIDE` and how an allow-list entry is tied to one function, as for the SAI2 pins and the expander bus); the negtest target in `tools/build-uhsdr.sh`.
- `firmware/keys/` (the decoder's interface only).
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_keys_glue.c`, how UHSDR reads its main tuning encoder (`drivers/ui/encoder/`; open by function), `drivers/pmr171/pmr171_full_pins.h`, `stm32h7xx_it.c` (the EXTI handlers).

## What to change

Worktree `~/Work/pmr171-wt/encoder`, branch `encoder` here, the fork at its `uhsdr/` on branch `encoder` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. `tools/check-pmr171-pins.py`: PD4 may appear only in one encoder set-up function in the keys glue, and only as an input with pull-up and its EXTI line. Any other mode on PD4 (output, alternate, analog), any write to its output, set or reset bits, or any use outside that function still fails. The negtest gains a case the check must catch: PD4 set up as an output.
2. Fork, under `PMR171_BOARD`: that set-up, the EXTI 4 interrupt on both edges reading PD4 and PD5 into the decoder, and its count fed to UHSDR's main tuning encoder in place of the timer UHSDR expects. The direction as the stock's comparison gives it; if UHSDR has a dial-direction setting, it still works. Upstream targets unchanged.
3. `docs/pin-map.md` (rows PD4, PD5 and the TX-side note) and `docs/hardware-reference.md` (the encoder), in our own words; the SWD list keeps the encoder's direction check. The pin map's count of pins the full image uses made to match the check (the SAI2 and expander bus pins were never listed).

## Leave alone

No device, no `openocd`, no flashing. PB5, PI9 and every other TX-side pin; PTT and the paddle inputs; PC8 and the power button; the other keys' wiring. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 37 warnings; `firmware-pmr171-negtest` still fails its pin check, on the new PD4 case as well as the old ones; `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin encoder` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/encoder.md` at your first commit and keep it current (items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/encoder.md` (at most 40 lines): commits in both repositories, the check's new rule and the negtest case, how the count reaches UHSDR, what the SWD read would confirm, Next.

## After

The coordinator merges `encoder`, then the next item in `STATUS.md` § Pick up here.
