# js8-tx: JS8 sending on the radio, through the TX check

Here `js8-tx` from `c8e1713`; fork `js8-tx` from `883d47a8`, fast-forwarded to the coordinator's bool-order fix `81c15147` (no fork commits of mine). No device calls, no ARM builds. js8-tx-2 (glue, replies, screen, size) below.

## Items

1. **Sending, portable half** (`9508d8e`). `firmware/js8/js8_run.[ch]`: fx_run's cases for JS8. fx_run is tied to the FT8 sequencer (`fx_seq`, parity, decode wait), so it stays unchanged and FT8's tests are untouched. One frame a slot, consecutive slots of the submode, each frame its own key-up (the glue asks through `RadioManagement_IsTxDisabled()`/`Request_TxOn()`, as FT8). Late limit a tenth of the slot (1500, 1000, 600, 3000 ms); audio lead to the submode's start (500, 200, 100, 500 ms). Watchdog 1-30 min (id 524 in the glue). `test_js8run`: 88 checks, 0 failed: start errors, each submode's long message in consecutive slots, late start, and every stop with no key-up in 10 slots after it.
   - Stops (FT8_TX's numbers): 1 the link, 2 refused, 3 TX ended (trip, TX timer), 4 another's TX or key, or a PTT over ours, 5 the starting link lost control, 6 watchdog, 7 late (key-up not on by the limit, or the next frame's slot missed: the rest is never sent), 8 done, 9 mode (glue). Nothing retries; a stop mid-message unkeys at once.
2. **What it sends** (`9508d8e`): `js8_run_start` takes a message as `js8_build` does ("K1ABC SNR?", "@ALLCALL GRID?", INFO?, HEARING?, directed text, plain data), a heartbeat or a CQ (one frame each). Automatic replies: on the link as JS8_SEND action 4 (bits as `js8_station.h` enum js8_auto), held in RAM, all off at each start (default chosen: not stored). Glue not written.
3. **Link** (`517db11`, rows `7cb4cbb`, web counts `b3c87f7`): JS8_SEND 0x9E (C; action 0 stop needs no control) and JS8_TX 0x9F (R: run, frame, frames, stop, flags 0x01 automatic, Hz, watchdog s, text up to 159); cap bit 18 `OPROTO_CAP_JS8_TX`. C codec and `t_js8_tx` round-trip and bad-input checks; Python codec (`CAP_JS8_TX`, `JS8_AUTO_MAX`), 3 good and 4 bad vectors, `vectors.json` regenerated; `web/oproto.js` types, layouts and checks, `web/test/oproto.test.js` vector counts 77→80, 54→58. ERROR 14 on the receive-only image: documented, glue not written.
4. **Glue** (js8-tx-2, fork `a92934a9`). `pmr171_js8_glue.c`: `Pmr171Js8_SendTick` each pass from the FT8 tick, beside `send_tick`, JS8 open or not (so closing JS8 stops with 9 and unkeys; the brief said from `Pmr171Js8_Run`, which runs only while open). Key-up only by `RadioManagement_Request_TxOn()` when `RadioManagement_IsTxDisabled()` is false; `Pmr171Ft8_Holding()` also true while `js8_run_keyed`; `Pmr171Ft8_TxAudio` takes `js8_tx_fill`'s samples at `AUDIO_SAMPLE_RATE` (FT8's path unchanged when JS8 is idle); `Pmr171Ft8_Others()` exports FT8's key and other-source checks. Link: JS8_SEND, JS8_TX on reply, on change and with FT8_STATE after HELLO and on control; cap bit 18 (`OP_CAPS` 0x7EE4F) only in the TX image; ERROR 14 and no `Pmr171Js8_Send` under `PMR171_RX_ONLY`. `js8_run.c` added to the image's sources (dropped by `--gc-sections` in rx). Checked with `arm-none-eabi-gcc -fsyntax-only` from the image's own make lines, TX and RX: 0 warnings. No host glue test: FT8's send glue has none to follow (only chan, txp, VOX and APRS glue tests exist); one needs stubs for the engine, the link, `ts` and RadioManagement, a job of its own.
5. **Automatic replies** (fork `a92934a9`): from `js8_station_heard` returning a reply, started only when the bits are set (JS8_SEND action 4, off by default, held in RAM until restart, kept across JS8 reopen), nothing sends, USB with TX audio USB, the link that set them holds control (its loss stops the reply, 5), and the operator's watchdog has time left (counted from the last JS8_SEND, not from the reply). Flag 0x01, the last action 1-3's Hz (1500 before one). One reply a list; never queued or retried.
6. **Screen** (fork `9e34e985`, mockup and panelsim `1af39f7`): the strip's RX becomes TX and n/m (red keyed, amber waiting for its slot) and the sort label becomes the text on the air; the bottom line shows TX n/m (AUTO for a reply) and the full text, else "Sends from the phone or laptop" (rx image: the old line). Mockup button "JS8 sending"; panelsim scene `js8tx` (frame 2 of 3). No send keys. `compare.py` not given the new scene.

## Size

`js8_run.o` 2098 B text on x86 `-Os` (ARM ~1.5 KB). Sending pulls in one more table than receive: `js8_jsc_sorted` (only `js8_jsc_encode`'s word search uses it; decode uses `js8_jsc_blob` and `js8_jsc_off`), 10 800 × 4 B = about 43 KB, plus `js8_jsc_encode` and `js8_build` code, ~2 KB. About 47 KB on ARM by estimate. `gen_tables.py` writes it as `uint32_t`; as `uint16_t` it would be 21.6 KB (Next). Measure in the image build.

RX image symbol check (once built): `arm-none-eabi-nm` on the rx ELF must show none of `js8_run_`, `Pmr171Js8_Send`, `Pmr171Js8_SendTick`, `js8_tx_prepare`, `js8_tx_fill`, `js8_jsc_encode`, `js8_jsc_sorted`, `js8_build`.


## Checks (on main `1af39f7`, fork `9e34e985`)

- `make -C firmware check test`: no failures (`js8run` 88 checks, 0 failed; VOX and APRS glue, both images, pass); FT8's tests unchanged and passing. pytest in `pmr171/`: 35 passed. `node --test web/test/`: 72 pass, 0 fail. panelsim `check.py`: host build 0 warnings, 0 new fork warnings, 19/19 scenes (`js8tx` new).
- No ARM image built (the coordinator's); TX and RX glue checked with `-fsyntax-only` only.

## Device run (owner at the radio, dummy load first)

1. JS8 Normal, USB, TX source USB, station set; JS8_SEND "@ALLCALL GRID?": key-up at :00/:15, tones 0.5 s in, unkey near 13.1 s; the strip shows TX 1/1 red, the line the text.
2. A three-frame text: three key-ups in consecutive slots, TX 1/3 to 3/3, nothing after.
3. TX lock on: stop 2, no carrier. Panel key mid-message: stop 4, the rest unsent. USB pulled: stop 5. Watchdog 1 min: stop 6. Mode to FT8 mid-frame: stop 9, unkeyed.
4. JS8_SEND action 4 SNR? from the laptop; a second station sends "<us> SNR?": one reply, AUTO 1/1, JS8_TX flag 0x01; link dropped first: no reply.
5. RX image: JS8_SEND gives ERROR 14, cap bit 18 clear, the nm check above shows nothing.

## js8-tx-3 (bank 1 room)

1. **Merge** `origin/flash-room` into `js8-tx`: main `6b1ed8b`, fork `cd53344f`; no conflicts.
2. **Table** (main, commit below "Report"): the brief and the code differ: flash-room's `gen_tables.py` already puts `js8_jsc_sorted` in `.bank2_ro` (`JS8_BANK2`), so it never landed in bank 1; sending costs bank 1 only its code. Now `js8_jsc_idx_t`: `uint16_t` in radio builds (`PMR171_BOARD && __arm__`, or `-DJS8_JSC_IDX16`), `uint32_t` on the host, whose list is the full 262 144 words (largest index 262 143, does not fit). Radio list `--words 10800`: largest index 10 799. The generated file has a `_Static_assert` on the width: the 10 800 list compiles with both widths, the full list with `-DJS8_JSC_IDX16` fails it (checked with host gcc). Readers: `jsc_find` in `js8_msg.c`, from `js8_jsc_encode`/`js8_build`, called by `js8_run_start` from `Pmr171Js8_Send` (link: `Pmr171Oproto_Poll` from `CatDriver_HandleProtocol`, `ui_driver.c` l.7704) and the auto reply in `Pmr171Js8_SendTick` (from `Pmr171Ft8_Tick`, l.7723): both `UiDriver_TaskHandler_MainTasks`, main loop, so check 5's rule holds. Host tests use uint32 as before, so they don't exercise the 16-bit path; only the image build does.
3. **Tests**: no host glue test (budget; needs stubs for the engine, link, `ts` and RadioManagement, a job of its own). `compare.py` not given `js8tx`: it needs `mockup_js8tx` in `tools/mockup-shot.js` (the mockup's `js8tx` view exists, `docs/screen-mockup.html` l.636), else compare reports it missing and exits 1.
4. **Size estimate** (not measured): sectors 8-9: blob 66 801 + off 43 200 + sorted 21 600 = about 131.6 KB of 256 KB in the full image (was about 153 KB with uint32), about 110 KB in rx (sorted dropped by `--gc-sections`). Bank 1: full about 91 KB free less the send code (~3.5 KB: `js8_run`, `js8_jsc_encode`, `js8_build`, glue) = about 87 KB free, over the 64 KB line; rx unchanged (about 150 KB free by flash-room's estimate).

- Checks on main `2370fea` (fork `cd53344f`): bank2 negtest 6 of 6 ok; pytest in `pmr171/` 35 passed; `node --test web/test/` 72 pass, 0 fail; `make -C firmware check test`: ran to the end (checked by the coordinator 00:58 UTC), no failure lines, last line "test_aprs_glue: 4 checks, 0 failed". Not run (budget): panelsim `check.py` (no panel code changed).

## js8-tx-4 (send glue tests, web panel)

Here `js8-tx-4` from `f16f0f5`, fork `js8-tx-4` from `1529d20d`. No device calls, no ARM builds.

1. **Glue tests** (`f2061e1`): `test_send_glue` and `_rx` in `make test`: the JS8 glue included whole, the FT8 glue built beside it, the link's JS8_SEND case and `OP_CAPS` cut from `pmr171_oproto_glue.c` by sed, stubs in `test/sendglue_stub/`. TX, 46 checks: FT8 and JS8 each key once in their slot with tones out; a stop unkeys on the next pass; nothing keys with TX disabled (stop 2), nor after it is enabled again; a 1 min watchdog stops (6) by 60 s and unkeys, nothing after; a JS8 mode change unkeys (9); automatic replies off by default, none with the setting off, the link down or TX audio not USB, one with all three, its link lost stops it (5), not retried. RX, 7 checks: caps without bits 14 and 18, JS8_SEND and its stop give ERROR 14, FT8_SEND too, no key-up. Mutation: the JS8 glue without its `IsTxDisabled()` guard fails 3 checks. No glue fault found, no fork commit. Built with `-Wno-sign-compare` (FT8 glue l.229 `n - i < 32u`, a host-only warning).
2. **Web panel** (`166db6b`): `js8.js` `send`, `stop`, `setAuto`, `txLine`; `js8-ui.js` and `index.html` a Send box shown with cap bit 18: message, offset Hz, Send, Heartbeat, CQ, Stop, "Answer queries automatically", and the TX line (frame n of m, the text on the air, watchdog, last stop). Stop goes by `s.send` at once: no await, no control needed, enabled whenever the cap is there; its state comes back as a `js8tx` event (`link.js` emits it). Defaults chosen: the automatic setting is one switch, all bits (0x7F) or none, unticked at each connect (JS8_TX doesn't report the bits); text upper-cased, spaces joined. `demo.js`: cap bit 18 (not with `rxOnly`), JS8_SEND (receive-only: ERROR 14, a stop too), a frame a slot, ~10 characters a frame, watchdog 6 min, stops 1, 6, 8, 9, and an automatic reply (flag 0x01) to a made-up message to our call. Tests in `test/js8.test.js`: the TX line and local refusals; against the demo: TX refused with JS8 off, frames 1/3-3/3 then stop 8, stop answered with no wait, an automatic reply, none after it is off, receive-only ERROR 14 and no cap bit.

- Checks (coordinator's change: named tests only) on main `166db6b`, fork `1529d20d` (unchanged): `test_send_glue: 46 checks, 0 failed`; `test_send_glue_rx: 7 checks, 0 failed`; `js8run: 88 checks, 0 failed`; `test_fxrun: 128 checks, 0 failed`; pytest in `pmr171/`: `35 passed in 0.82s`; `node --test web/test/`: `tests 74, pass 74, fail 0`. Full `make check test` left to the merge check. Not run: panelsim (no panel code changed).

## Next

- Coordinator: build both images; check 5 "layout ok"; measure bank 1 and 8-9; run the RX symbol check above.
- `mockup_js8tx` in `mockup-shot.js` then `js8tx` in `compare.py` SCENES.
- Owner, in a browser: the Send box against the demo, then the device run above from the panel.
- Per-command automatic-reply bits in the panel if wanted (the link takes them; the panel sends all or none).
