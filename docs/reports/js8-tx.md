# js8-tx: JS8 sending on the radio, through the TX check

Here `js8-tx` from `c8e1713`; fork `js8-tx` from `883d47a8`, fast-forwarded to the coordinator's bool-order fix `81c15147` (no fork commits of mine). No device calls, no ARM builds. Stopped at the call budget: items 1 (glue half), 2 (glue), 4 not done.

## Items

1. **Sending, portable half** (`9508d8e`). `firmware/js8/js8_run.[ch]`: fx_run's cases for JS8. fx_run is tied to the FT8 sequencer (`fx_seq`, parity, decode wait), so it stays unchanged and FT8's tests are untouched. One frame a slot, consecutive slots of the submode, each frame its own key-up (the glue asks through `RadioManagement_IsTxDisabled()`/`Request_TxOn()`, as FT8). Late limit a tenth of the slot (1500, 1000, 600, 3000 ms); audio lead to the submode's start (500, 200, 100, 500 ms). Watchdog 1-30 min (id 524 in the glue). `test_js8run`: 88 checks, 0 failed: start errors, each submode's long message in consecutive slots, late start, and every stop with no key-up in 10 slots after it.
   - Stops (FT8_TX's numbers): 1 the link, 2 refused, 3 TX ended (trip, TX timer), 4 another's TX or key, or a PTT over ours, 5 the starting link lost control, 6 watchdog, 7 late (key-up not on by the limit, or the next frame's slot missed: the rest is never sent), 8 done, 9 mode (glue). Nothing retries; a stop mid-message unkeys at once.
2. **What it sends** (`9508d8e`): `js8_run_start` takes a message as `js8_build` does ("K1ABC SNR?", "@ALLCALL GRID?", INFO?, HEARING?, directed text, plain data), a heartbeat or a CQ (one frame each). Automatic replies: on the link as JS8_SEND action 4 (bits as `js8_station.h` enum js8_auto), held in RAM, all off at each start (default chosen: not stored). Glue not written.
3. **Link** (`517db11`, rows `7cb4cbb`, web counts `b3c87f7`): JS8_SEND 0x9E (C; action 0 stop needs no control) and JS8_TX 0x9F (R: run, frame, frames, stop, flags 0x01 automatic, Hz, watchdog s, text up to 159); cap bit 18 `OPROTO_CAP_JS8_TX`. C codec and `t_js8_tx` round-trip and bad-input checks; Python codec (`CAP_JS8_TX`, `JS8_AUTO_MAX`), 3 good and 4 bad vectors, `vectors.json` regenerated; `web/oproto.js` types, layouts and checks, `web/test/oproto.test.js` vector counts 77→80, 54→58. ERROR 14 on the receive-only image: documented, glue not written.
4. **Screen**: not done.

## Size

`js8_run.o` 2098 B text, 832 B data+bss on x86 `-Os` (ARM Thumb likely ~1.5 KB). The run struct is about 430 B (16 frames of 14 B and the 160-byte text). Risk for the flash: `js8_build` calls `js8_pack_data`, which calls `js8_jsc_encode`; on the radio that links the JSC encode path and its tables unless the dictionary is capped or the glue sends Huffman only. To measure in the image build.

## Checks (on `b3c87f7`, fork `81c15147`)

- pytest in `pmr171/`: 35 passed. `node --test web/test/`: 72 pass, 0 fail. `test_oproto`: 80 good, 62 bad vectors, 0 failed. `test_js8run` 88/88.
- `make -C firmware check test`: running at hand-back (pid 3615542, log /home/user/.claude/jobs/8d7d82b5/tmp/js8tx-checks.log)
- panelsim `check.py`: not run; nothing in the fork changed.

## Device run (owner at the radio, dummy load first; after the glue)

1. JS8 Normal, USB, TX source USB, station set; JS8_SEND "@ALLCALL GRID?" on a dummy load: key-up at :00/:15, tones 0.5 s in, unkey near 13.1 s.
2. A three-frame text: three key-ups in consecutive slots, nothing after.
3. TX lock on: stop 2, no carrier. Panel key mid-message: stop 4, the rest unsent. USB pulled: stop 5. Watchdog 1 min: stop 6.

## Next

- Glue in `pmr171_js8_glue.c` (include after UHSDR's headers): a `js8_run` ticked from `Pmr171Js8_Run` beside `send_tick`'s pattern; `Pmr171Ft8_Holding()` also true while `js8_run_keyed`; `Pmr171Ft8_TxAudio` hands the samples to `js8_tx_fill` at 48 kHz while JS8 sends; JS8_SEND/JS8_TX in `pmr171_oproto_glue.c` (ERROR 14 under `PMR171_RX_ONLY`, cap bit 18 only in the TX image, JS8_TX after HELLO and on control); automatic replies from `js8_station_heard` when idle, link_up 1, flag 0x01.
- Then item 4 (mockup, `pmr171_js8_ui.c`, panelsim `js8` sending case), and the JSC encode size question above.
