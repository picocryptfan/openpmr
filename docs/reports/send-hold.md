# send-hold: hold TX on through an FT8 or FT4 send, and no PC audio at the unkey

Brief `docs/briefs/send-hold.md`, 30 Nov 2026. Base here `5d43fcb` (branch `send-hold`), fork `489cf871` (branch `send-hold`). Fixes `send-review` findings 1 and 2. Line numbers are in the fork's `mchf-eclipse/` unless the path starts `firmware/`.

## Items

1. **The hold.** Here `d455cda`: `fx_run_keyed()` is true while the run is KEYING or SENDING, from the key-up request until the unkey. Every stop sets the run to IDLE or WAIT, so it goes false at once on `fx_run_stop` (the link's Stop, a mode change, a new station, an encode failure) and in the tick that sees the watchdog, the link's loss, another key or request, TX ended by anything but the send (a protection trip, the TOT), a refused key-up or the late limit. Fork `dfb4816f`: `Pmr171Ft8_Holding()` returns it, and the PTT handler's release branch (`drivers/ui/radio_management.c`, the `else if` beside `Pmr171Vox_Holding()`) is skipped while either holds, unless `ts.tx_stop_req` is set, as for VOX.
   - Trip and TOT: `Pmr171TxProtect_Unkey` clears `ptt_req` and calls `RadioManagement_SwitchTxRx(TRX_MODE_RX)` itself, so the hold can't keep TX on through a trip; the release branch isn't on that path. The next FT8 tick sees `!tx_on` in SENDING and stops with 3 (ENDED): the run is IDLE, so it never keys again by itself. The hold never keys anything: only `ptt_req` does, set once per FXR_KEY.
   - TX protection's `key_req` (`pmr171_txprotect_glue.c` `Pmr171TxProtect_Tick`): **not changed, not needed.** In `firmware/txprotect/txprotect.c` `key_req` is used only to hold a trip's latch (`quiet_ms` is reset by `keyed || key_req`), and while keyed `keyed` resets it anyway. Nothing trips on keyed with no request. A send's key-up request is `ts.ptt_req`, already counted; after a trip the run is IDLE and asks nothing.
   - Host test `test_fxrun` `t_hold` (new; `fx_run_keyed` didn't exist before): keyed from the request, and false after each of Stop, watchdog, link lost, other key, a PTT request over ours, ended (trip or TOT, then 6 slots with no key-up), refused (no retry), late, a restart while keyed, and the normal end (then the next CQ keys and holds again).
2. **The unkey order.** Fork `dfb4816f`, `pmr171_ft8_glue.c` `send_tick`: at FXR_UNKEY `tx_audio` goes to 1 (the hook writes zeros) instead of 0, and `tx_buf` to NULL. It goes to 0 only when `fx_run_audio_free()` (here `d455cda`) says so: no send keyed, no unkey waiting, and TX is off, or another key or a PTT request holds TX (so a panel PTT, CAT or the link's PTT taking over gets its own audio, not our silence). `ft8_close` sets 1 rather than 0 when the send's audio was on, so a mode change while keyed is silent too; the hook at 1 doesn't touch the arena. Host test `t_hold`: not freed while an unkey waits or TX is still on, freed once TX is off, freed at once for another key.
3. **Receive-only image.** `Pmr171Ft8_Holding()` is a macro for `0` under `-DPMR171_RX_ONLY` (`pmr171_ft8_glue.h`); the function is in the glue's send block. `nm`: see Checks.

## Checks

Pending.

## Device run (not done; with the owner at the radio, into a dummy load)

1. FT8, USB, source DIG, a callsign set, CQ from the link: TX comes on in the slot, holds for the whole send (about 12.6 s), unkeys at its end, and keys again in the next slot of its parity. FT8_TX shows no stop 3.
2. During a send, Stop from the link: TX goes off within a pass or two; no PC audio on the air (play a tone from the PC meanwhile).
3. FT4: the same as 1 with a 7.5 s slot.

## Next

Checks and builds.
