# tuner: report (roadmap 25)

Branches `tuner` (trace, core), `tuner-3`, `tuner-glue` (merged 4387a12), `tuner-4` (this job: main from 4387a12, fork from 6f16010c).

## Trace, core, tuner-3 (short)
- Relays: 20 latching relays on exp 5/6, two coil codes each on exp 6's three 4-bit groups, only changed relays pulsed, 10 ms each; 4-11 one bank, 12-19 the other, 0-3 four configuration patterns, bypass the first. Stock matches RAM only.
- Core (`firmware/tuner/`, `test_tuner`): layout by model and variant, coarse grid, line and pattern searches, stops at 1.20; accept 3.0, auto off, 160 readings, 20 s; ends on any trip (SWR included), PTT, stop, power up, unkey, limits, TOT. The relay planner (tuner-glue-2): one coil at a time, held one tick, the group's code latched back.
- tuner-3: long TUNE's handler `0x08057618` (medium); the stock skips its SWR trip during a tune (Waiting on me 23: ours ends on it). TUNER_STATE 0xA8, cap bit 23.
- tuner-glue: fork `pmr171_tuner_glue.c/.h`; long TUNE tunes at PA_LEVEL_MINIMAL, short TUNE on/off; SET menu rows (config ids 566-570), matches 571-618.

## tuner-4 item 1: exp 6 (static; `docs/hardware-reference.md`, "Exp 6: source latch and tuner coils share it")
- One stock writer moves relays (`0x0805cd58`): per changed relay, code into its group, strobe, 10 ms; groups 0 and 2 hold the strobe low 10 ms then raise it; group 1 leaves exp 5 bit 10 low (high for the writes). No earlier code is put back after a pulse (high).
- The source state (`0x0805ccc4`, PTT and start-up among its callers) pulses group 0 through the same strobe: code 5 on its first case (strobe held low during a tune), code 6 then 4 on the others (high). So the source state and the tuner share group 0, likely relays 2 and 3 (medium). Exp 5 bits 9, 13: the source code only (high).
- Polarity: groups 0 and 2 take code for position 0, code + 1 for 1; group 1 the reverse (medium). Our planner's guess (2i for position 1 everywhere) differs in groups 0 and 2.
- Our glue before this job: with the tuner off (the default) its first tick pulsed all 20 relays to bypass; each pulse latched the group's old code back, which under the likely enable reading is a second coil pulse; group 1 never lowered exp 5 bit 10; bypass's relay 2 and 3 codes need not match the receive state. So a pulse could leave the receive or TX path on the wrong relay state.
- Change (fork 25774fcf): relay writes held off unless built with `PMR171_TUNER_RELAYS`. Off: no exp 5 or 6 write after start-up, the planner's moves count as done, no tune or auto tune starts ("Tune held off: relays untested"). Not a host test: the hold is in the glue, and the right writes need the SWD reads first. Start-up's own pulse of exp 5 bits 14 and 10 (expander_start) is unchanged.

## Item 2: cap bit 23
- The board is known before the link init: `Pmr171Expander_Init` (from `Board_Init`, before the main loop) runs `rfp_board_identify` once; the links are set up on the first `Pmr171Oproto_Poll`, from the main loop's CAT handler, with the bit only when `Pmr171Tuner_Present()` (high). No change.

## Item 3: panelsim scene: not done, out of calls.

## Commits and checks
- Fork 25774fcf; main e2ba69f (hardware reference), this report.
- Merge check 29 (3 Dec 2026, main c0a64ef, fork 67b5be95): pass, with the tuner's fork glue in both images.

## Next
- Panelsim scene: the tuner's rows in UHSDR's SET menu (`MENU_PMR171_SET`) and the tuning text, in `tools/panelsim/check.py`.
- SWD reads of exp 5 and 6 with the tuner switched, no key-up: strobe low as enable or edge, the codes' polarity, what relays 2 and 3 do in receive and TX; then fix the planner's codes and drop the latch-back, and turn `PMR171_TUNER_RELAYS` on.
- Then each key-up with the owner there and their OK, into a dummy load, at the lowest step. STATUS Waiting on me 23 stays the owner's.
