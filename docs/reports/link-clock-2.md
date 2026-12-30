# link-clock-2: times read out of order in the link
Branch `link-clock-2`, cut from `stock-day` (`a70a3db8f`). Read in the code; nothing here was tried on a radio.

## What went wrong
`Pmr171Oproto_Poll` reads its `now` once. `usb_pass(now)` then takes the bytes queued by then, each with the time the USB interrupt gave its packet, which can be 1 ms newer. `opctl_poll(.., now)` follows with the older `now`. An unsigned `now - stamp` is then about 4 billion ms, so every "that long ago?" test says yes. The keep-alive said lapsed, and the carrier dropped as a repeat came in.

`oproto_elapsed(now, since, limit)` (`firmware/oproto/oproto.h`) is the mend: over only when the two times are `limit` or more apart in both directions of the counter. A plain signed compare would also do for the carrier, but the refusal's and KISS's stamps can stand for weeks, and a signed one reads them as new again after 24.8 days.

## Every place looked at
"Wraps" means that a stamp newer than the `now` beside it can happen in the firmware's order of calls.

| Place | Stamped by | Compared by | Wraps | What a user saw |
|---|---|---|---|---|
| 1. Keep-alive, `oproto_ka_expired` | the USB packet | the pass's `now` | yes, mended | the carrier drops, reason 3, as a repeat arrives |
| 2. Key-up not in TX by 500 ms, `opctl_poll` `ptt_ms` | the PTT's packet | the pass's `now` | yes, mended | a PTT on refused at once, reason "TX check" |
| 3. Unanswered prompt, 60 s, `opctl_poll` `prompt_ms` | the CONTROL's packet | the pass's `now` | yes, mended | an app's question refused before it was drawn, then for 10 s more |
| 4. 10 s after a refusal, `held_off` `refused_ms` | the key press, main loop | an older CONTROL's packet, read after it | yes, mended | the question comes straight back; with USB control on Allow, control taken back on the radio is given again |
| 5. KISS frame open, `kiss_port_busy` in `usb_busy` | the USB packet | the pass's `now` | yes, mended | a KISS frame over two packets: a PTT off's bytes in its data end the transmission |
| 6. Our decoder, `oproto_dec_feed`, `oproto_dec_busy` | the USB packet | the pass, or the next packet | yes, signed already | |
| 7. The session's 5 s, `rtsrule_idle` (`heard_ms`, `op_rx_ms`) | the USB packet | the pass's `now` | yes, signed already | |
| 8. RTS held before a HELLO, `rtsrule_holds` | the USB interrupt | the HELLO's packet | yes, signed already | |
| 9. Receive audio's hold, `oprxa_hold_poll` | the main loop, later | the pass's `now` | yes, signed already | |
| 10. A held key of the link, `link_keys_poll` | the KEY's packet | the pass's `now` | yes, signed already | |
| 11. A CAT PTT on too old, `Pmr171Cat_PttLate`, the port's fall | the USB interrupt | the tick, read just before | yes, within a few instructions; left | nothing: it answers as if the fall came a moment later, which it did |
| 12. The lost USB request, `CDC_Rx_Poll` | the USB interrupt | the tick, read just before | the same; left | nothing: asked again with the interrupt masked |
| 13. Meters, state, spectrum and GPS due, `due` | SUBSCRIBE's packet | the pass's `now` | GPS only; left | nothing: a SUBSCRIBE sends one GPS at once anyway |
| 14. The session's 5 s on Bluetooth, `bt_rx_ms` | the main loop | a later `now` of the same loop | no | |
| 15. Bluetooth's microphone PTT, prompt and hold-off, `btmod.c` | the loop's one `now`, or an earlier one | the same or a later one | no | |
| 16. KISS byte by byte, `kiss_port_take`, `kiss_goes_on` | a packet | a later packet | no | |
| 17. The USB queue, `usbq.c`: `usbq_resuming`, `usbq_put`, `take_stamp`, `usbq_stop_feed` | an earlier packet, or the main loop before it | a later packet or pass | no | |
| 18. KISS sends' 10 s wait, 60 s hold and rest, `pmr171_aprs_glue.c` | the main loop | a later tick's `now`; a send's end leaves that tick | no | |
| 19. Stock CAT's open frame and serial hold, `pmr_frame_poll`, RS-232 | the main loop | the same `now` or later | no | |
| 20. A CAT key-up left alone, `cat_tx_idle`, `cat_dtr_gone` | the main loop; the fall read before the tick | the same or later | no | |
| 21. FT-817's cut command, `cat_driver_sync_data` | the USB interrupt | adds, doesn't subtract | no | |
| 22. The PTT stop, `pmr171_pttstop_glue.c` | interrupts for `pad`, `down`, `up` (signed already); the tick for the rest | the tick | no | |
| 23. App text, the I/Q poll gap, restart, update, CW text, the pushes | the main loop | the same or later; CW text is signed | no | |

23 rows: 5 mended, 5 signed already, 3 that can but do no harm, 10 that can't. The brief names a 125 s wait: a search of the link, KISS, opctl, CAT, Bluetooth and stream code for 125 finds none. The 60 s waits are rows 3 and 15.

## What each mend adds at worst
| Mend | Before | Now | Added to a carrier that should end |
|---|---|---|---|
| 1. Keep-alive | 1000 ms after the last repeat, to the next pass; or at once by mistake | 1000 ms after the last repeat's arrival, to the next pass | 0 ms |
| 2. Key-up not in TX | 500 ms, or at once by mistake | 500 ms after the PTT's arrival, to the next pass | 0 ms (the radio isn't in TX; the keep-alive runs beside it) |
| 3. Prompt; 4. hold-off | 60 s, or at once; 10 s, or none for a CONTROL from before it | 60 s; 10 s | no carrier |
| 5. KISS frame open | 500 ms, or at once | 500 ms | 0 ms: a PTT off outside a frame is heard as before |

A stamp ahead of `now` by the whole limit or more counts as over, so a time that makes no sense ends the carrier.

## Tests
New checks: `test_oproto`, the keep-alive at 999 and 1000 ms and with a `now` 1 and 3 ms older, at five places of the counter, the wrap and 2^31 among them. `test_opctl` `stamps`, the glue's order with frames stamped 0 to 3 ms after the pass's `now`: the first key-up, twelve repeats, then the lapse to the millisecond; the 500 ms, the 60 s, the 10 s. `test_kissport`, the idle limit both ways. `test_usbq` `newer`, the real `usb_pass` with a KISS frame over two packets and a PTT off in its data.

On `e540550dc` (the code is `209aad604`): `test_oproto` 0 failed, `test_opctl` ok, `test_kissport` 31 checks and `test_usbq` 2,703 checks, 0 failed. Fourteen more that build the changed files or sit beside them, 0 failed: `opports`, `btmod`, `btcat`, `usbrx_glue`, `pttend`, `pttover`, `linktxoff_glue`, `linkburst_glue`, `linkkeys_glue`, `streams_glue`, `restart_glue`, `helloack_glue`, `musicapp`, `aprs_glue`. `armsyn.sh`: 31 files, 0 with errors. The full host suite and a firmware build were not run.

Each mend undone in a copy, its test then fails: the keep-alive 5 checks of `test_oproto` and 61 of `test_opctl` (with a plain signed compare in its place, 6 of `test_oproto`), the key-up 49, the prompt 25 and the hold-off 25 of `test_opctl`, the KISS frame 4 of `test_kissport` and 12 of `test_usbq`, the transmission ended by the data among them.

## Next
The merge check, then a firmware build and a keyed run over the link with the repeats at 250 ms: that the drop is gone on a radio is not known until then.
