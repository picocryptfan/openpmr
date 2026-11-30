# oproto-fix: the link's PTT path fixed, its state machine as a host-tested module

Job of 29-30 Nov 2026 (brief `docs/briefs/oproto-fix.md`), branch `oproto-fix` here (from `d4a30c8`) and in the fork (from `pmr171` `ca83c679`). No device, no flashing.

## Commits
- Here: `9c449c0` `firmware/opctl` with `test/test_opctl.c`, and `oproto.c`: a HELLO drops the link's PTT and sets listen-only before HELLO_ACK. `9cb0dc5` docs: `protocol.md` §5 and §6 (new 6.6, 6.7), roadmap 51 and 75.
- Fork: `4ea40cfa` the glue on opctl (findings 2 to 9, filter set, scale; `UiSpectrum_Pmr171Scale`); `723dfb1f` the `ChangeFrequency` backstop.
- Brief and code differ: the stock CAT glue has no filter command (`pmr171_cat_glue.c`: "filter ... not wired yet"), so the filter set follows UHSDR's encoder path instead.

## Findings, fixes, tests
1. STATE_SET with SET_RX or SET_TX while TX is on, asked for (`ts.ptt_req`) or the link holds PTT: ERROR 7 (busy), nothing changed (`opctl_may_retune`; test "a frequency set while keyed"). Backstop: `RadioManagement_ChangeFrequency` in TX asks `Pmr171TxPolicy_Check` on the new dial frequency; refused, it doesn't move, ends tune or calls `SwitchTxRx(RX)` (else sets `tx_stop_req` when a switch is running), and the link gets PTT_STATE 1 with the policy's reason (`Pmr171Oproto_TxRefused`, test "TX left the bound"). The encoder and the FT-817 SET_FREQ meet it too. RF in TX, from the code: no. The only synthesizer this image drives is the receive LO (`pmr171_pll_tune`), retuned only in RX, and the PLL glue refuses in TX; `osc` is the Si5351 when found, else the dummy. What moved in TX was `ts.tune_freq`, the coupling factor and the filter relays (`SetHWFiltersForFrequency`), under power. Medium: the TX synthesizer isn't driven by this image (`tx-protect.md`), not traced further.
2. Take-back: a rising edge of the radio's PTT line (`Board_PttDahLinePressed`, read each pass) while the link holds PTT, or LEFT whenever the link has control (the key is spent): unkey, ACCESS 0 reason 6 (and PTT_STATE off 6), "USB control taken back" on the screen for 3 s; repeats get reason 2, and after a new accept still nothing keys until PTT off. Tests "the operator's stop". In CW the dah paddle is the same line. Whether the press then keys the radio itself is UHSDR's own PTT handling, not traced (device step 3).
3a. A HELLO resets access, PTT and the prompt, in the link and in opctl (test "a second HELLO"). 3b. The interrupt counts DTR changes (`op_lines`); Poll compares before it drains the ring, so a close and reopen inside one pass closes the session (test "close and reopen").
4. The prompt takes a short press begun at least 300 ms after its first drawing (`opctl_shown`); held or earlier presses are spent and answer nothing. Press start: the glue stamps the pass that first sees `ks.button_pressed`, late by at most one pass. Refusal window default 10 s: a page looping on CONTROL can raise the prompt at most once per 10 s, so a key meant for something else rarely meets it, and an operator who refused by mistake can ask again soon. The 60 s timeout counts as a refusal; a new HELLO or a reopen doesn't clear it (tested).
5. After an off the client didn't ask for (reasons 1, 3, 6), PTT on gets PTT_STATE off with that reason until PTT off (tests "repeats after the lapse", "latch on and off", "a trip").
6. The receive interrupt stamps `op_rx_ms`; the drain takes the head and the stamp together and feeds the link with it, so the keep-alive and the idle timeout count from arrival. One stamp per drain (the newest packet's).
7. Once a HELLO claimed the port (`rts.hello`), every packet goes to our link until DTR falls.
8. The pre-check asks about the TX VFO in split (test "split"). Also finding 10: a stock key-up still pending now gets reason 4.
9. `protocol.md` §5: replies are dropped only while the host isn't reading.
- Mutation check: 15 of 15 hand mutations of opctl and the HELLO fix fail the suite (script in `/tmp`, removed).

## Filter set and scale (fork glue)
- STATE_SET's filter: the nearest width among UHSDR's applicable paths for the mode (`AudioFilter_IsApplicableFilterPath`, `FilterInfo[..].width`), stored in `ts.filter_path_mem` and applied by `AudioDriver_SetProcessingChain`, as the encoder does; ignored in TX. STATE reports the path in use.
- SPECTRUM: floor = -200 x offset / db_scale (0.1 dB re an FFT bin magnitude of 1), step = 200 / (db_scale x gain), from the scope's own formula; both 0 when there's no scale. The floor moves with the scope's sliding offset. The field says dBm and the frame can't say "relative": protocol 1.1 needs a reference flag (or a byte: 0 calibrated dBm, 1 dB re full scale) beside the floor; layout left alone. The u8 step loses up to 0.05 dB a step.

## Size
- opctl on the M7 at -Os: 800 B text, no RAM. Image against `channels-store.md`'s figure: text 602,564 to 605,348 (+2.8 KB), bss 122,832 to 122,880 (+48 B).

## Checks (here `9cb0dc5`, fork `723dfb1f`)
- `make -C firmware check test` all pass, opctl ok (on `9cb0dc5`); hamlib 33/33; pytest 30 passed; `node --test web/test/` 16/16; panelsim 5/5, 0 new warnings; pinmap 84/85 pass, IDR 4/4.
- `firmware-pmr171` rc 0, 37 warnings (37 at the base, per `channels-store.md`; none in the changed files), layout, EEPROM, pins 44/44, saicheck 15/15, flash guard 59/59: run on the tree committed unchanged as `723dfb1f`; `firmware-pmr171-negtest` (after the commit) rc 0, 37 warnings, 5 pin problems; `-boot` 4 warnings, 11/11; `both` 5 and 38. No tracked file deleted.

## Device steps (owner there)
1. Confirm LEFT and RIGHT in the key map (SWD read with the keys held) before any accept test.
2. Region lock on, two 1 kHz steps inside a band's top edge, link key-up into a dummy load, turn the encoder up past it: TX ends, PTT_STATE 1 with the policy's reason, no relay click on the way, the display back where TX was. Not with region lock off: the next edge is the hardware one, past filter boundaries (`oproto-fix-review.md` step 3, `tx-move-fix.md`).
3. Link key-up with TOT-TIMER OFF: the radio's PTT, then (new accept) LEFT, ends it; the notice shows; the page's repeats key nothing; note whether holding PTT keys the radio itself.
4. Filter set: STATE_SET 500 Hz in CW and 2.4 kHz in USB: the filter box shows the nearest path, STATE its width.
5. Scale: one carrier at two dB/div settings: its level above the floor reads the same in dB from SPECTRUM.

## Next
The xhigh review of the fork diff before any key-up from the link. Open: a reopen with HUPCL off keeps DTR high and isn't seen; bytes queued before a reopen go to the new session (the gates refuse them); §2 and §3 of `protocol.md` could mention the 10 s window and HELLO reset (left to channels-proto's edits); protocol 1.1's scale flag.
