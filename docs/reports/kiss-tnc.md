# kiss-tnc report

Job `kiss-tnc` (brief `docs/briefs/kiss-tnc.md`), 30 Nov 2026. Base: main `742e652` merged with `origin/master` (`2c9b918`, no conflicts), fork `8ce6ad63`. No device calls.

## Items
1. **The split** (main `84b5de1`, `7457533`; fork `4b9dbcbc`). `firmware/packet/kissport.[ch]`: per port, a FEND outside an A5 or `C3 5A` frame opens a KISS frame, kept until the closing FEND; idle 500 ms (as `OPROTO_IDLE_MS`) drops the partial and counts it (`idle_drops`). USB: a packet goes to the CAT unless ours or KISS's (`kiss_port_wants`), then byte by byte, our decoder first while inside a frame. Bluetooth: btmod's new `SP_KISS` split at a FEND (`feed_kiss` op, last in `bt_ops_t`). Tests: `test_kissport` (17 checks: KISS, A5 and our frames interleaved, split across packets, FENDs and a FESC inside our PING, the idle cut, heard, bounds), a new `test_btmod` block (KISS, A5 and ours interleaved on USART1).
2. **KISS to the air** (fork `4b9dbcbc`, main `7457533`). New setting KISS TNC, config id 548 (`EEPROM_PMR171_KISS_TNC`), `EEPROM_FIRST_UNUSED` 549, default off, menu item after APRS SYMBOL (not in the receive-only image's menu). Tests: `test_aprs_glue` (13 new checks: off refused, queued, a busy channel holds it, keyed when clear, the frame decodes off the TX audio, bounds, 10 s drop, turning it off ends a send), `test_aprs_glue_rx` (2 new: every KISS send refused, no TX).
3. **Air to KISS** (fork `4b9dbcbc`). `pmr171_dec_glue.c` sends each decoded packet record once (`Pmr171Oproto_KissOut`) as KISS data to each port that sent a good KISS frame since it opened; a port closing (DTR, USB gone, Bluetooth drop) clears that. Dropped where the port has no room (`kiss_out_drops`). Glue only, no host test.

## How a KISS frame reaches the TX check
Port bytes, `kiss_port_take`, `kiss_dec` (port 0 data only), `kiss_rx` in the oproto glue, `Pmr171Aprs_SendKiss`: refused with KISS TNC off, not AX.25, off the FM path, or a link on the other port in control; else queued. `kiss_turn` in `Pmr171Aprs_Tick` waits for a clear channel with p-persistence each slot time (dropped after 10 s), then `start(W_KISS)`, the entry a link's frame takes: `RadioManagement_Request_TxOn`, so the TX check runs in `RadioManagement_SwitchTxRx`; every end condition from `aprs-tx-fix` holds (FM branch, frame time plus 500 ms, frequency change), and KISS TNC turned off ends it. Under `PMR171_RX_ONLY`, `SendKiss` returns `OPE_TX_REFUSED` and no send code is built.

## Defaults and choices
- Channel access from KISS commands, any port, not stored: TX delay 100 to 500 ms, slot time 10 to 500 ms, TX tail up to 100 ms, persistence as sent, half duplex always. Until a TX delay or tail comes, the beacon keeps 40 and 3 flags. A 1 s TX delay failed the existing "longest frame within 4 s" check (4347 ms), so the bound is 500 ms (the KISS default).
- Persistence and slot time gate KISS sends only; the beacon keeps its own busy hold (`bcn_tick`). Open: the brief may have meant both.
- One KISS send is refused while a link on the other port holds control (my choice).
- A KISS frame for a port other than 0 is dropped and does not make the port heard. Sent frames are not echoed as KISS.
- The worktree's `firmware/third_party` submodules were empty: copied from the main checkout as files.

## Check results
Runner `/tmp/kiss-tnc/run.sh` on main `7457533`, fork `4b9dbcbc` (summary `/tmp/kiss-tnc/summary.txt`). Before it: `test_kissport`, `test_aprs_glue` (59, 0 failed), `test_aprs_glue_rx` (4, 0 failed), `test_btmod`, `test_btmod_rx`, `test_opports` passed on the same code. Runner: `make -C firmware check test` 0 failures; hamlib 33 passed, 0 failed (6 answers differ from the radio, as before); pytest 35 passed; node 69 passed, 0 failed; `firmware-pmr171` and `firmware-pmr171-rx` built, layout, EEPROM, pin and bool-order checks ok. The logs hold no `warning:` lines, so the count of 37 was not compared. `firmware-pmr171-negtest` was still running at hand-back.

## What a device run would confirm
1. APRSdroid over Bluetooth (KISS) sees a beacon decoded on the radio, KISS TNC off.
2. The CAT on USB and Bluetooth still works with a KISS program attached; the web app's HELLO still works.
3. With the owner at the radio and their OK: KISS TNC on, one frame from APRSdroid keyed through the TX check and heard on another receiver.

## Docs made out of date
`docs/protocol.md` § links (KISS beside A5 and `C3 5A`), `docs/coverage.md` row "AX.25, KISS TNC", the settings list: none updated here.

## Next
Read the negtest line in `/tmp/kiss-tnc/summary.txt` (runner pid in the hand-back) and confirm the warning count, then the coordinator merges. Counters `kiss_refused`, `kiss_out_drops`, `idle_drops` are not reported anywhere yet.
