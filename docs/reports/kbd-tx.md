# kbd-tx: RTTY and PSK text sent from the app (TEXT_SEND targets 2 and 3)

Written 3 Dec 2026 by the kbd-tx job. Fork `kbd-tx` 0e0d8a10 and f37539f1 (header order), main `kbd-tx` 57ee4aa (tests), dfdf3d1 (web). Brief vs code: the modulators don't end TX when the buffer runs dry (they idle); they end it at an EOT (0x04), so the glue puts one when the buffer empties.

## The send (`pmr171_cwtext_glue.c`, `dt_`; tests `test_cwtext_glue`, `dt_tests` and `dt_stop`)
- Every rule seen failing first: 55 of 263 checks failed before the glue (all sends answered BAD_VALUE), and each rule then removed one at a time (15 mutants) failed at least one check: mode change 2, operator's PTT or key line 1, control taken back or session end 2, TX drop (protection trip, TX timer) 4, TX refused (1.5 s, no TX) 6, buffer not read for 3 s 2, PTT press hook 1, clear flag 4, TX let go when it asked 9, another port BUSY 1, TX policy 5, wrong mode 9, IRQs off for writes 1, BUSY while the EOT is out 1, type-ahead held 4.
- Control: the link lets text through only in control (as for CW); the clear flag alone, from any link, empties the queue and lets TX go at once. A stop (any rule but the operator's own PTT or key) empties the buffer and asks TX off, pending or up; no rule re-keys after it (checked 2 s on for each).
- Wrong mode: target 2 outside RTTY, 3 outside PSK (or the radio not in its digital mode) answers ERROR TX_REFUSED, as CW's does; so do TX lock and the TX range, checked at the send and again before the TX request.
- Buffer safety: the audio interrupt is the buffer's one reader, and every writer is in the main loop; the glue's append (all of it or none, at most 126 characters) and its reset run with IRQs off, a few microseconds. The harness counts any write with IRQs on: 0.
- The EOT: put when the buffer runs dry in TX; text in the moment before TX ends answers BUSY (the EOT can't be taken back). A 3 s stall in TX (the radio's macro screen holds the buffer) stops it.
- TEXT_STATE for 2 and 3: speed 0, queued (less the EOT), room 126 less queued in that mode, else 0. Cap bits 5 and 12 already set; the OP_CAPS comment names RTTY and PSK.
- Receive-only image: none of it is compiled; TEXT_SEND there gets ERROR UNKNOWN_TYPE (the code; the brief says refused) and the caps don't list bit 5.

## The web app and the echo (`decoders.js` TextSend, `decoders-ui.js`, `index.html`; `test/kbdtx.test.js`)
- In kbd-rx's fold: text box, Send (send now), Queue (held until Send), Clear queue (no control needed), the queue count. Off with the reason when not connected, without control, or the radio not in RTTY or PSK: the mode is read from TEXT_STATE_GET 2 and 3 (room above 0), asked at connect and at each STATE mode change. ERROR answers shown in words.
- Echo: sent characters show as TEXT_STATE's queue counts down (pushed up to twice a second and when it empties); no new message or field.

## Checks (fork f37539f1, main dfdf3d1)
- firmware-pmr171 rc=0 135s warnings=37 errors=0, bank 1 97036 B free; firmware-pmr171-rx rc=0 135s warnings=37 errors=0, bank 1 149340 B free. First full build failed the bool order check (header after stdbool), fixed in f37539f1.
- Layout: `layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff`.
- Host: cwtext glue: 263 checks, 0 failed (before 192); cwtext glue rx-only: 1 checks, 0 failed (before 1); web node 147 pass, 0 fail (before 144); `make -s check` rc=0.

## The owner's radio test (dummy load, each key-up with the owner's OK)
With the TX timer on as a backstop. Fixes from review-fix-kbd in: text waits in the radio's link queue until Send asks TX, and only from RX. From review-fix-kbd-2: a Send while TX is up for another reason is refused as busy and never keys later.
1. RTTY mode, app in control: send "RYRYRY CQ TEST"; TX keys, the text goes, TX drops after it; the echo fills.
2. Same in PSK31.
3. Mid-send, Stop: RTTY ends TX at once, PSK about 1 s later (its postamble). Mid-send, a PTT press on the Bluetooth mic (the wired mic's PTT isn't read yet): the send ends; TX stays up until the PTT is released. The box says what didn't go out ("Not sent").
4. Change mode mid-send: TX ends, nothing re-keys; the rest shows as not sent.
5. Queue text in RX, wait 5 s: nothing keys. Then Send: it keys, sends and ends.
6. TX lock on, Send: refused, nothing keys.
7. PSK: Stop mid-send, then Queue within 1 s: nothing more goes out and TX ends about 1 s after the Stop. Then, once TX is down, Send: a new send keys and ends (a Send before TX is down is refused as busy).
8. RTTY: hold the Bluetooth mic's PTT, Queue from the app: nothing goes out. Release: nothing keys.
9. Start recording a keyer macro on the radio, then Send from the app: refused as busy, nothing keys, the macro has none of the text.
10. RTTY: hold the Bluetooth mic's PTT, press Send from the app: refused ("TX is up: wait for receive"), nothing goes out. Release: nothing keys.
11. Olivia (olivia-tx, olivia-tx-2): dummy load, the lowest power, the owner's OK for each key-up. USB, the digital TX source, Olivia on (Listen) at 8/250, centre 1500 Hz; fldigi on another receiver set to Olivia 8/250 at the same dial and centre. Before Send the box shows the air time ("About 12 s on air in Olivia 8/250 for 11 characters." for "CQ VE0XYZ K"). Send it: TX keys, fldigi prints the text, TX drops after Olivia's tail, the echo fills. Then a longer text: Stop mid-burst: TX ends at once and the box says what didn't go out ("Not sent"). Then hold the Bluetooth mic's PTT and press Send: refused as busy, nothing goes out; release: nothing keys. While a burst is on air, typing more and pressing Send: refused beside the box, nothing added.

Next: a device check of both modes; whether the radio's own keyboard text, left in the buffer, should block a link send.
