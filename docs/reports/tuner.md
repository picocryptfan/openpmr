# tuner: report (roadmap 25)

Branches `tuner` (trace, core 4b8f13c, d50517d), `tuner-3` (e71e257, d669d50), `tuner-glue` (this job, main from 4e3cb9c, fork from f95a7198).

## Trace (b35a318), core, tuner-3 (short)
- Relays: 20 latching relays on exp 5/6, two coil codes each on exp 6's three 4-bit groups, only changed relays pulsed, 10 ms each (high); 4-11 one bank, 12-19 the other, 0-3 four configuration patterns, bypass the first; which side: guess. Stock matches RAM only.
- Core (`firmware/tuner/`, `test_tuner` 521 checks): layout by model and variant, coarse grid, line and pattern searches, stops at 1.20; defaults accept 3.0, auto off, 160 readings, 20 s; ends on any trip (SWR included), PTT, stop, power up, unkey, limits, TOT; bypass unless within accept.
- tuner-3: the stock's tune keyer, long TUNE's handler `0x08057618` (medium); the stock skips its SWR trip during a tune (STATUS Waiting on me 23 open: ours ends on it). TUNER_STATE 0xA8, cap bit 23, 7 bytes (`test_oproto` `t_tuner_state`).

## tuner-glue (fork `pmr171_tuner_glue.c/.h`)
- Relay driver: one coil at a time; a relay's code latched in its group (0-3 bits 0-3 by exp 5 bit 14, 4-11 bits 4-7 by exp 6 bit 13, 12-19 bits 8-11 by exp 5 bit 10), held one 10 ms tick, then the group's code from before latched back; only changed or unknown relays; a tune's start and bypass forget every position. Moves only in RX, or keyed by the tune at PA_LEVEL_MINIMAL. Code 2i for position 1, 2i+1 for 0: guess.
- Conflict to settle by SWD: `expander-audit` reads exp 6's groups as the source latch (codes 4, 0xB, 0xA at rest, 5 and 7 on key); the tuner trace reads them as coil codes. Both are static readings of the same writes. The driver restores the latch's code after each pulse, so the receive codes stay; whether a held code drives a coil is not known.
- The tune (main loop, 10 ms tick, before txprotect): TUNE long -> every relay to bypass (all pulsed), then `tun_start`; keyed through `RadioManagement_Tune` at `PA_LEVEL_MINIMAL` as the sweep; the engine asks `Pmr171TxPolicy_CheckTx` at start and before each key-up; while relays move its clock and readings are held. Ends: txprotect trip or key-up refusal (SWR included), PTT (`ptt_req`, CAT, dah line), a TUNE press, power up, unkey, step or time limit, TOT, the sweep starting, and the glue's own clock 3 s past the time limit. Bypass on a miss unless within the accept limit (engine). Refused in TX and while the sweep runs. A tune turns the tuner on. Auto (off by default): `tun_auto_want` on a normal TX, the tune after the unkey.
- Key: long TUNE (`UK_A_TUNE_TX`) tunes, as the stock (the manual's "long TUNE to tune", high; tuner-3's handler, medium); short TUNE (`UK_A_TUNER`) tuner on/off; either stops a tune. Text on the bottom line; the end in plain words (`tun_result_text`) through the main loop's note line (`UiDriver_ShowTxProtect`).
- Menu (SET, TX image): TUNER off/on (off), TUNER AUTO OFF/1.5-8.0 (OFF), VSWR-TUNER 1.5-8.0 (3.0), TUNER TIME 2-40 s (20), TUNER STEPS 20-1000 (160), TUNER STATE (read only). Config ids 566-570.
- Also: layout by model and variant (no row: NO TUNER, cap bit 23 clear); band trim only when matched in TX; TUNER_STATE to every session on change; match record config ids 571-618, written after the unkey only on a change, never the serial EEPROM.

## tuner-glue-2 (this job)
- Fork 7482a128: the relay driver now steps the core's planner (`tun_rly_step`/`tun_rly_done`), the same behaviour. Main 4b1aac2: the planner in `firmware/tuner/` with a host test (34 new checks: groups, coil codes 2i/2i+1, one coil at a time, each held at least one 10 ms tick, the group's code latched back, only changed relays, a failed pulse retried). It passed once its own check was corrected (relay 5's wanted state was off, so code 3).
- Fork c39e2c12: TUNER_STATE's push state declared only with PMR171_CAT (5 unused-variable warnings in panelsim's build). Main 4a41648: panelsim stubs for `softi2c_write`, `expander_set/output`, `expander_startup`, `pmr171_expanders`, `Pmr171Codec_BusFree` (no expander started, so no relay moves).
- The glue compiled clean first time on the target: no error, no warning in a changed file (the one fork warning, ui_driver.c `samples`, is upstream's, in panelsim's known list).

## Checks
- `firmware-pmr171` (fork 4970858b plus the planner edit, before 7482a128 was committed): rc 0, 37 warnings, none in changed files; layout: bank 1 115592 B free (floor 65536).
- `firmware-pmr171-rx` and `both` (fork 7482a128, main 4b1aac2): rx rc 0, 37 warnings, bank 1 159860 B free; bootloader rc 0, upstream firmware rc 0, 38 warnings, none in changed files.
- `test_tuner` 555 checks, 0 failed (main 4b1aac2).
- panelsim `check.py` (fork c39e2c12, main 4a41648): main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 38/41 scenes pass; failing besides keys, keysentry, keysmake (known, coordinator's check 19): none
- `make -s -C firmware check test` (main 4b1aac2, before the stubs commit): panelsim exit 1; 26 suites with 0 failed; failures: calib: ok (0 failed);txprotect: ok (0 failed);chanstore: ok (0 failed);

## Exp 6 question (item 3): not done, out of calls. The conflict above stands; static reading still to do.

## Next
- Item 3: `tools/stock-ana.sh` with a `STOCK_ANA_DIR` outside every repository: the writers and readers of exp 6's three 4-bit groups, source latch or coil codes or both; write it in `docs/hardware-reference.md` ("Tuner relays").
- Panelsim: a scene for the tuner's menu rows and the tuning text. The tuner rows are in UHSDR's SET menu group (`MENU_PMR171_SET`), not uiapps' SET page (`ua_menu_rows`, 5 rows, unchanged), so the scene must open the UHSDR menu.
- Whether `pmr171_board` is known when `oproto_link_init` sets cap bit 23 (not checked).
- Device, in order: SWD reads of exp 5/6 with the tuner switched, no key-up: relay polarity, code-to-position, the configuration sides, and whether a held group code drives a coil (settles the conflict); then each key-up with the owner there and their OK, into a dummy load, at the lowest step.
- STATUS Waiting on me 23 (the SWR trip during a tune) stays the owner's.
