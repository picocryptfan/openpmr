# bt-fw: our firmware runs the Bluetooth module, plus MUSIC that lets the phone go

Building lane, 30 Nov 2026, from `docs/briefs/bt-fw.md`. No device calls. Marks: high (read in the stock's code or a device check), medium, guess.

## Commits
- pmr171-open-source `bt-fw`: 736c06c (`firmware/btmod`, `test/test_btmod.c`), then this report.
- pmr171-uhsdr `bt-fw`: e2fdfb16 (`pmr171_bt_glue.c/.h`, settings, pins, CAT hooks, Makefile).

## What each part does
1. Boot probe (`bt_poll`): at 115200 `AT+QV` (a reply with `QV`: family A), then `AT+BAUD` (`BAUD`: family B), then at 9600 `AT+BAUD8` (`OK`: moved, set up at the next boot, no names this boot), then back to 115200. The cycle runs 3 times at most (the stock's loop at 0x0805DF88, so each command gets 3 tries), then "not detected". One command per poll, 500 ms per reply (ours), never waiting.
2. The family byte `bt_family()` / `Pmr171Bt_Family()`: 0 probing, 1 A, 2 B, 3 moved, 4 not detected. Read only, not stored, so it takes no config id.
3. Set-up, the stock's order (bt-modes §1, high). A: `AT+TD` (name found: skip) `AT+BD<name>`, `AT+TM` / `AT+BM<name>`, `AT+CA<vol x 2>`, `AT+BG0`, `AT+T6`/`AT+UUFFF0`, `AT+T7`/`AT+U1FFF1`, `AT+T8`/`AT+U2FFF2`. B: `AT+NAMA` (found: skip both) `AT+NAME<name>`, `AT+NAMA<name>`, `AT+CALEN1`, `AT+VOLUME<vol>`, `AT+SING`, `AT+MICVL<mic>`, `AT+RST`. A query waits for its value or the time-out; a write waits for any line or the time-out. Commands end in CR LF (guess).
4. Names from the per-model table `bt_model_for(model, A)`: `<model>-BT` for the stock's 8 models, USART1 on PB6/PB7 at 115200 for all (uart-trace).
5. Serial split (`bt_rx`): while every parser is idle, `C3` goes to our protocol's decoder and `A5` to the stock CAT parser, each keeping the bytes while it says it is in a frame; `04` starts a mic frame; printable bytes make a module line (replies, `CONNECTED`); the rest is dropped. A frame held 500 ms idle lets the stream go.
6. Mic PTT: `04 00 00` press, `04 00 01` release (bt-modes and uart-trace give that order; medium, not read in the dispatcher). A press keys only when `tx_check` passes (the fork: TX not disabled and `Pmr171TxPolicy_KeyUp`, then `RadioManagement_Request_TxOn`, checked again in SwitchTxRx). Unkeyed on release, on a module line with `DISCONNECT` (guess for the text), on a USART1 line error, and when no release comes within the TOT (the radio's TOT setting; when it is off, 180 s).
7. MUSIC (`bt_music`): the PMR-171's row holds the route from check 4: expander 0 mask 0x4100 (in: bit 8 set, bit 14 clear), expander 2 mask 0x1800 (in: bits 11, 12 clear), and the stock's flag `S`+0x64 bit 6 for reference; ours is `bt_t.music`. None of these bits is TX-side. At boot the route is switched out (bit 14 and bits 11-12 high, the levels check 4 saw with MUSIC closed). Open: refused with no module set up or no route; else route in, volume to the MUSIC setting. Close: route out (with or without a module), then the family's stop command and the normal volume.

## Commands with no stock source (guesses)
- The stock sends no pause or disconnect (its Bluetooth strings, uart-trace § Bluetooth; owner's check 4). A: `AT+CB` (play/pause in the KT1025A/BT201 class's public set, guess: a toggle). B: `AT+DISC` (disconnect, JDY-class naming, guess). Both sit in `pause_cmd[]` in `btmod.c`.
- A has no mic level command known: setting 493 is stored and not sent on A.
- MUSIC's volume change goes out without `AT+RST` (the stock resets B after `AT+VOLUME15`, which would drop the phone's link).

## Defaults and config ids
- 492 `EEPROM_PMR171_BT_VOL` 0-15, 5 (the stock's B boot value; on A this sends `AT+CA10` where the stock sent `AT+CA30`).
- 493 `EEPROM_PMR171_BT_MIC` 0-15, 5. 494 `EEPROM_PMR171_BT_MUSIC_VOL` 0-15, 15 (A: `AT+CA30`). 495 not used. No menu rows yet.
- Only the PMR-171 has a route; the other 7 models refuse MUSIC until theirs is read.

## Left, and why
- Our protocol over Bluetooth: the split hands `C3` frames to `feed_oproto`, but the oproto glue has a USB decoder only, so the fork's `feed_oproto` drops them for now. Next: a per-port decoder in `pmr171_oproto_glue.c` with replies on USART1.
- The read-only family setting over our protocol: the fork has no settings tree on the protocol yet (no MENU_ITEM or SETTING in the oproto glue); `Pmr171Bt_Family()` is ready for it.
- No MUSIC screen calls `Pmr171Bt_Music()` yet. FT-817 5-byte commands on Bluetooth are not routed (dropped).

## Pin check
- `pmr171_full_pins.h` gains PB6/PB7 (`PMR171_FULL_BT_*`); neither is on pin-map's TX-side list. The checker itself is unchanged.

## Tests (final commits: 736c06c here, e2fdfb16 in the fork)
- `make -C firmware check test`: exit 0, no FAIL line; `test_btmod` 0 failed (open, close, close with no module, both families' order, recovery, not detected, interleaved stream, PTT press, release, refused check, TOT, link drop).
- `firmware-pmr171`: rc 0, 37 warnings, none from the changed files; layout, EEPROM, pins (PB6, PB7 now listed), SAI checks pass. `firmware-pmr171-negtest`: rc 0, 37 warnings, pin negative test ok.

## Untested until a device run
1. Which family this unit answers as, and the probe's timing against the module's start-up.
2. CR LF endings, the reply texts the queries match, the link lines' text.
3. The mic frames' polarity, with the owner there for the key-up.
4. MUSIC open and close: the four expander bits (read back as check 4 did) and whether the phone stops with `AT+CB` or `AT+DISC`.

## Next
- Review, then the oproto per-port decoder on USART1, the family and the three settings in the menu and protocol tree, a MUSIC screen, and device rows 1-4 above.
