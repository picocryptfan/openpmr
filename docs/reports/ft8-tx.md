# ft8-tx: FT8 and FT4 sending on the radio, through the TX check

Here `ft8-tx` from `e567cfc`; fork `ft8-tx` from `7a96b70b`. No device calls. Written 30 Nov 2026 by the ft8-tx job.

## Items

1. **Station** (fork `0413ab60`). Ids 525-532 (`EEPROM_PMR171_FT8_STATION`): the callsign in 525-530, the grid in 531-532, 2 characters an id, low byte first; empty by default. Set by the new FT8_STATION (0x95, control needed): "CALL GRID", "CALL" or "" (clears). Checked by `fx_run_call_ok` (3-11 of A-Z 0-9 /, a digit, no / at either end) and `fx_run_grid_ok` (AA00 form or empty); a bad one is ERROR 3. Menu SET › "FT8 STATION", read only, NONE when empty. With no callsign `fx_run_start` gives FXR_E_CALL and nothing sends (`test_fxrun` "no callsign").
2. **Sending** (here `1340e05` module and test, `893aedd` link; fork `0413ab60`). New portable `firmware/ft8/fx_run.[ch]`: the controller between the link, the sequencer (`fx_seq`) and the TX request. FT8_SEND (0x96, control needed): stop, CQ, answer a decode (its text as FT8_LIST gave it), or one message sent once. The glue asks for each key-up as VOX does: `RadioManagement_Request_TxOn()` only when `RadioManagement_IsTxDisabled()` is false, so `RadioManagement_SwitchTxRx`'s TX check (hardware bound, TX lock, region, range) decides; TX protection (SWR trip, TX timer) holds as for any TX. Samples: `fx_tx_fill` at 48 kHz in `tx_processor.c`, replacing the USB audio while a send is keyed (silence from key-up until the audio starts), level 16384 (-6 dBFS). Needs USB mode and TX audio source USB (`TX_AUDIO_DIG`), else ERROR 9; FT8 or FT4 decoding must be on (ERROR 9). RF = dial + Hz (200-2900).
   - Timing: key-up asked at a slot of our parity; audio starts with a lead so the tones begin 0.5 s in. Late limit `fx_run_late_ms`: a tenth of the slot, 1500 ms FT8, 750 ms FT4. Nothing keys later than that, and TX not on by then is unkeyed with stop 7. A send that would run into the next slot is cut (stop 7). Waits for the other side's decode up to half the limit.
   - Stops (FT8_TX `stop`): 1 the link's stop, 2 refused (the request gone and no TX), 3 TX ended by a trip, the TX timer or anything else, 4 another's TX or key (a panel key, CAT PTT, the link's PTT, VOX, tune, a PTT press over ours, a key-up while waiting), 5 the starting port lost control or closed, 6 the watchdog, 7 late, 8 done (the message sent, the QSO done or the sequencer gave up), 9 the mode, USB mode or TX source changed. Every stop unkeys at once and ends the sequence: nothing retries; a new FT8_SEND is needed (`test_fxrun` t_stops: 10 slots, no key after each).
   - Not done: 13-character free text. ft8_lib's `ftx_message_encode` packs standard and nonstandard messages only, so action 3 takes those (for example "W9XYZ K1ABC 73"); a free-text packer is Next.
3. **TX watchdog** (`1340e05`, fork `0413ab60`). Id 524 `EEPROM_PMR171_FT8_WD`, 1-30 min, default 6; menu SET › "FT8 TX WD". Counted on the local clock from the last FT8_SEND; at 0 the sequence stops and unkeys at once (stop 6). `test_fxrun` t_watchdog.
4. **State** (`893aedd`, fork `0413ab60`). FT8_TX (0x97): run, sequencer step, last stop, parity, Hz, watchdog seconds left, the text on the air. Pushed (through `Pmr171Oproto_PushFt8`) when run, step, stop, text or the watchdog's minute changes; FT8_STATE and FT8_TX are sent to a port after its HELLO and when it takes control; FT8_STATE is pushed when the mode changes, the menu's change too. HELLO carries no client caps, so "HELLO with the FT8 cap" is read as every HELLO.
5. **Receive-only image** (fork `0413ab60`). Under `PMR171_RX_ONLY` the glue has no send code; FT8_STATION and FT8_SEND get ERROR 14 (`OPE_RX_ONLY`); cap bit 14 is not set. fx_tx.c, fx_seq.c, fx_run.c are in the fork's SRC for both images and rely on `--gc-sections` to drop them from rx. NOT YET SHOWN: no host glue test and no rx build ran (Next).
6. **Makefile** (`1340e05`). `build/test_ft8` and `build/test_fxrun` depend on `ft8/fx.h`, `fx_seq.h`, `fx_ring.h`, `fx_search.h`, `fx_run.h`.

## Link

Types 0x95 FT8_STATION (both ways), 0x96 FT8_SEND (client), 0x97 FT8_TX (radio); error 14 receive only; cap bit 14 FT8 sending. `docs/protocol.md` rows; C codec, `pmr171/` (`T`, `CAP_FT8_TX`, `Err.RX_ONLY`, a rest tail's maximum now checked on decode), 5 good and 5 bad vectors.

## Checks

- `test_fxrun` 57 checks, 0 failed (`1340e05`). `test_oproto` 61 good, 34 bad, 0 failed; `pytest -q` in `pmr171/` 33 passed (`893aedd`).
- `node --test web/test/`: 35 pass, 2 fail (`893aedd`): "every good vector both ways" and "every bad channel payload is refused", `OprotoError: type 149`: the web codec doesn't know 0x95-0x97. The brief allows only the counts in `web/`; `ft8-tx-web` adds the types. Expected until then.
- `make -C firmware check test`: exit 0, every suite ok, `test_vox_glue_rx` ok; `make -C firmware hamlib`: exit 0 (here `e414d1c`, fork `0413ab60`).
- `tools/panelsim/check.py`: first exit 1, `ui_driver.c` didn't compile: the new `#include <stdbool.h>` in `pmr171_ft8_glue.h` clashed with UHSDR's `bool` (an int). Fixed in fork `884bda05` (no stdbool, `Pmr171Ft8_TxMsg` returns int); then 0 warnings, 0 new fork warnings, 5/5 scenes pass (`dddf2b5`, fork `884bda05`). The host tests and hamlib above ran on fork `0413ab60`, before that header change.
- Not run: the three fork builds (`firmware-pmr171`, `-rx`, `-negtest`): the call budget ran out while the merge check held the build lock. The fork's glue changes are compiled by no build yet.

## Device run (owner at the radio, dummy load first)

1. FT8 on, USB, TX source USB, station set from the link; CQ on a dummy load: key-up near :00, the tones 0.5 s in, unkey near 13.1 s; power and spectrum at -6 dBFS.
2. TX lock on, then region lock outside the region: FT8_SEND gives FT8_TX stop 2, no carrier, no retry.
3. TX timer short (40 s) against a send: stop 3. A panel key and the PTT during a send: stop 4.
4. Pull the USB cable mid-send: unkeyed (stop 5). Watchdog 1 min: stop 6.
5. Decode slices against the 750 ms wait: the answer's step after a reply lands in the next slot.

## Next

- First: `make -C firmware check test` again on fork `884bda05`, then the three builds one at a time through `tools/build-uhsdr.sh` (warnings 37; layout, EEPROM and pin checks; `ft8_lib` clean), then `nm` of the rx image for `fx_tx_`.
- Run the checks above and the three builds; confirm 0 `fx_tx_` symbols in the rx image (`nm`).
- A host glue test for the rx refusal (as `test_vox_glue_rx`).
- Free text (13 characters) packer; the report sent in an answer is +00 (the link's line carries the SNR, FT8_SEND doesn't).
