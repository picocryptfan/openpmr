# send-hold: hold TX on through an FT8 or FT4 send, and no PC audio at the unkey

Brief `docs/briefs/send-hold.md`, 30 Nov 2026. Base here `5d43fcb` (branch `send-hold`), fork `489cf871` (branch `send-hold`). Fixes `send-review` findings 1 and 2. Line numbers are in the fork's `mchf-eclipse/` unless the path starts `firmware/`.

## Items

1. **The hold.** Here `d455cda`: `fx_run_keyed()` is true while the run is KEYING or SENDING, from the key-up request until the unkey. Every stop sets the run to IDLE or WAIT, so it goes false at once on `fx_run_stop` (the link's Stop, a mode change, a new station, an encode failure) and in the tick that sees the watchdog, the link's loss, another key or request, TX ended by anything but the send (a protection trip, the TOT), a refused key-up or the late limit. Fork `dfb4816f`: `Pmr171Ft8_Holding()` returns it, and the PTT handler's release branch (`drivers/ui/radio_management.c`, the `else if` beside `Pmr171Vox_Holding()`) is skipped while either holds, unless `ts.tx_stop_req` is set, as for VOX.
   - Trip and TOT: `Pmr171TxProtect_Unkey` clears `ptt_req` and calls `RadioManagement_SwitchTxRx(TRX_MODE_RX)` itself, so the hold can't keep TX on through a trip; the release branch isn't on that path. The next FT8 tick sees `!tx_on` in SENDING and stops with 3 (ENDED): the run is IDLE, so it never keys again by itself. The hold never keys anything: only `ptt_req` does, set once per FXR_KEY.
   - TX protection's `key_req` (`pmr171_txprotect_glue.c` `Pmr171TxProtect_Tick`): **not changed, not needed.** In `firmware/txprotect/txprotect.c` `key_req` is used only to hold a trip's latch (`quiet_ms` is reset by `keyed || key_req`), and while keyed `keyed` resets it anyway. Nothing trips on keyed with no request. A send's key-up request is `ts.ptt_req`, already counted; after a trip the run is IDLE and asks nothing.
   - Host test `test_fxrun` `t_hold` (new; `fx_run_keyed` didn't exist before): keyed from the request, and false after each of Stop, watchdog, link lost, other key, a PTT request over ours, ended (trip or TOT, then 6 slots with no key-up), refused (no retry), late, a restart while keyed, and the normal end (then the next CQ keys and holds again).
2. **The unkey order.** Fork `dfb4816f`, `pmr171_ft8_glue.c` `send_tick`: at FXR_UNKEY `tx_audio` goes to 1 (the hook writes zeros) instead of 0, and `tx_buf` to NULL. It goes to 0 only when `fx_run_audio_free()` (here `d455cda`) says so: no send keyed, no unkey waiting, and TX is off, or another key or a PTT request holds TX (so a panel PTT, CAT or the link's PTT taking over gets its own audio, not our silence). `ft8_close` sets 1 rather than 0 when the send's audio was on, so a mode change while keyed is silent too; the hook at 1 doesn't touch the arena. Host test `t_hold`: not freed while an unkey waits or TX is still on, freed once TX is off, freed at once for another key.
3. **Receive-only image.** `Pmr171Ft8_Holding()` is a macro for `0` under `-DPMR171_RX_ONLY` (`pmr171_ft8_glue.h`); the function is in the glue's send block. `nm`: see Checks.

## Checks (here `d455cda` code, fork `dfb4816f`)

- `make -C firmware check test`: exit 0, no FAIL; `test_fxrun` 117 checks, 0 failed. `make -C firmware hamlib`: 33 passed, 0 failed (6 answers differ from the radio, as before). `pytest -q` in `pmr171/`: 33 passed. `tools/panelsim/check.py`: 0 warnings, 0 new fork warnings, 5/5 scenes.
- `tools/build-uhsdr.sh`, one at a time: `firmware-pmr171` rc 0, 38 warnings; `firmware-pmr171-rx` rc 0, 37; `firmware-pmr171-negtest` rc 0, 38. Layout, EEPROM, pins, flash guard (59/59), saicheck and the negative tests pass.
- Warnings: none new. The merge check's own logs in the main checkout's `build/uhsdr/` (07:34 local) have the same counts, 38/37/38, and the same list. The 38th, in both full images, is there before this change: `-Wlto-type-mismatch` on `Pmr171Vox_Holding` (`pmr171_vox_glue.h:17`, "return value type mismatch" with `pmr171_vox_glue.c:62`): some unit sees `bool` as another type. Not fixed here (out of scope); worth a look, as the PTT handler reads that return value. `Pmr171Ft8_Holding` raises no such warning.
- `nm fw-i40h7-pmr171-rx.elf`: no `fx_tx_`, `fx_run_`, `Pmr171Ft8_Holding` or `send_tick` symbol (0 matches). The full image has the send (`RUN.lto_priv`, `fx_tx_`: 1 match; LTO folds most of it).

## Device run (not done; with the owner at the radio, on the owner's antenna through the ATU)

Rewritten after `hold-review` (`docs/reports/hold-review.md` finding 1). Before any step: VOX off, no CAT program keyed, the ATU tuned for the band, the lowest power, the FT8 watchdog (id 524) at 1 min. Each key-up needs the owner there and their OK for it.

1. No key-up: FT8_SEND with TX lock on, then with the source not DIG. Expect stop 2 and code 9, and no RF.
2. With the owner's OK: one FT8 text send (a text send goes idle after one send). TX holds about 12.6 s and unkeys, with stop 8.
3. With the owner's OK: during a send, Stop from the link with a tone playing from the PC. TX goes off within a pass or two, with no tone on the air.
4. With the owner's OK: FT4, as in step 2, with a 7.5 s slot.
5. Last, and only with the owner's OK for each slot: a CQ, which keys every slot of its parity until Stop or the watchdog. Stop it after two slots.

## Next

The coordinator merges both branches; then the Opus xhigh read of the hold, before any image with sending is flashed; then the device steps above with the owner there.
