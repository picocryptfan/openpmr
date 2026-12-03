# tuner: report (roadmap 25)

Branches `tuner` (trace, core 4b8f13c, d50517d), `tuner-3` (e71e257, d669d50), `tuner-glue` (this job, main from 4e3cb9c, fork from f95a7198).

## Trace (b35a318), core, tuner-3 (short)
- Relays: 20 latching relays on exp 5/6, two coil codes each on exp 6's three 4-bit groups, only changed relays pulsed, 10 ms each (high); 4-11 one bank, 12-19 the other, 0-3 four configuration patterns, bypass the first; which side: guess. Stock matches RAM only.
- Core (`firmware/tuner/`, `test_tuner` 521 checks): layout by model and variant, coarse grid, line and pattern searches, stops at 1.20; defaults accept 3.0, auto off, 160 readings, 20 s; ends on any trip (SWR included), PTT, stop, power up, unkey, limits, TOT; bypass unless within accept.
- tuner-3: the stock's tune keyer, long TUNE's handler `0x08057618` (medium); the stock skips its SWR trip during a tune (STATUS Waiting on me 23 open: ours ends on it). TUNER_STATE 0xA8, cap bit 23, 7 bytes (`test_oproto` `t_tuner_state`).

## tuner-glue (fork `pmr171_tuner_glue.c/.h`)
- Relay driver: one coil at a time; a relay's code latched in its group (0-3 bits 0-3 by exp 5 bit 14, 4-11 bits 4-7 by exp 6 bit 13, 12-19 bits 8-11 by exp 5 bit 10), held one 10 ms tick, then the group's code from before latched back; only changed or unknown relays; a tune's start and bypass forget every position. Moves only in RX, or keyed by the tune at PA_LEVEL_MINIMAL. Code 2i for position 1, 2i+1 for 0: guess.
- Conflict to settle by SWD: `expander-audit` reads exp 6's groups as the source latch (codes 4, 0xB, 0xA at rest, 5 and 7 on key); the tuner trace reads them as coil codes. Both are static readings of the same writes. The driver restores the latch's code after each pulse, so the receive codes stay; whether a held code drives a coil is not known.
- Layout from `tun_layout(pmr171_board.model, .a)`; no row: no tuner, menu row TUNER shows NO TUNER, cap bit 23 clear, the keys say so.
- The tune (main loop, 10 ms tick, before txprotect): TUNE long -> every relay to bypass (all pulsed), then `tun_start`; keyed through `RadioManagement_Tune` at `PA_LEVEL_MINIMAL` as the sweep; the engine asks `Pmr171TxPolicy_CheckTx` at start and before each key-up; while relays move its clock and readings are held. Ends: txprotect trip or key-up refusal (SWR included), PTT (`ptt_req`, CAT, dah line), a TUNE press, power up, unkey, step or time limit, TOT, the sweep starting, and the glue's own clock 3 s past the time limit. Bypass on a miss unless within the accept limit (engine). Refused in TX and while the sweep runs. A tune turns the tuner on. Auto (off by default): `tun_auto_want` on a normal TX, the tune after the unkey.
- Key: long TUNE (`UK_A_TUNE_TX`) tunes, as the stock (the manual's "long TUNE to tune", high; tuner-3's handler, medium); short TUNE (`UK_A_TUNER`) tuner on/off; either stops a tune. Text on the bottom line; the end in plain words (`tun_result_text`) through the main loop's note line (`UiDriver_ShowTxProtect`).
- Menu (SET, TX image): TUNER off/on (off), TUNER AUTO OFF/1.5-8.0 (OFF), VSWR-TUNER 1.5-8.0 (3.0), TUNER TIME 2-40 s (20), TUNER STEPS 20-1000 (160), TUNER STATE (read only). Config ids 566-570.
- Trim: with a tuner row the meter's band trim applies only when `tun_trim_applies` (matched, in TX); no row: as before.
- TUNER_STATE: after HELLO, on taking control (beside FT8_STATE; HOP_STATE is not in the fork), and on a change of state, band or end (readings at most every 250 ms), to every port with a session, retried until taken. Cap bit 23 from `Pmr171Tuner_Present()` at link init.
- Match record: config ids 571-618 (4 x u16 per band: stored|side, l|c masks, SWR x100, 0), additive in UHSDR's config store (NB_OF_VAR 1023 on the PMR-171, EEPROM_FIRST_UNUSED 566 -> 619), read at the first tick, written after the unkey only when a band's value differs; never in TX, never the serial EEPROM.

## Commits
- Fork 4970858b (glue, hooks, menu, config, oproto); main panelsim build list.

## Checks
- Pending.

## Next
- Run `make -s -C firmware check test` on this branch's head (merge check).
- Fork glue: relay writes through exp 5/6 coil codes, menu rows, the tune key, the trim gate, sending TUNER_STATE (on change, after HELLO, on taking control) and setting cap bit 23; then the store record (config store, never the serial EEPROM).
- Device: relay polarity and sides by SWD before any key-up; each key-up with the owner there and their OK.
- Stock, if wanted: confirm `0x08057618` is long TUNE's handler (the key table), and what mode 4 and `ts+0x1e1` are.
