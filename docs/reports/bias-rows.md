# Bench rows for the bias mend (bias-offset): each key-up only with the yes of the radio's owner, there and watching
Image: `firmware-pmr171-devbias` from commit 38a0918e2, shown as "dev-bias-" and the commit. By the probe only: never by stick, app or web page.
sha256 of the .bin: 8830d0d9c6b1da731184bd919aafd5ab2545b69b54f513fd59b71d09379e845c
Settings › Transmit › "10 and 17 m bias": off, half, full. Off at every start (a restart turns it off), read at the key-up, never saved.

Set-up
- Dummy load, internal tuner bypassed, 30 s or more between key-ups. "10 m and 6 m TX" on, "Power set by" Steps, "TX timer" 2 min (120 s), "PA temp limit" 55 C.
- 12.0 V for every heat row. Another voltage only where a row says so, and never for longer than it says.
- Thermocouple on the driver's own case (the RD06HHF1), not the radio's housing. A second one, if you have it, on one of the RD15HVF1 pair's.
- No TUNE, and no FM on 10 m, with the bias on: FM there goes out at about 14 W whatever the step.
Stop on: 50 C on either case, 5.0 A, 0.3 A more than the same key-up read at 3 s, 1 dB less power, any trip, or your own limits. The radio's own limit is too slow for these times: only the thermocouple and the current protect the driver.
Write down at each key-up: channel 2's word from the TX record (the high half of its DAC word), watts, volts, amps before the drive and at the top, PA temperature before and after. The word shows whether the bias was really on. Never put it, or any bias value, in anything public.
Read the whole hump at f/2: its peak in 1 kHz RBW, its width 10 dB down, and its sum over that width.
"Ramp": CW key-down, drive up and back twice in about 8 s, analyzer on half the carrier, 1 kHz RBW.

First, in this order
0. No drive. 28.500 USB, no sound, 3 s: off, half, full; then 3.600 USB the same, off (4). Amps only. How much of the extra current is there without drive? Send this one before row 10.
10. Heat, 28.500 CW, step 9, started within 2 C of the room each time. Each second: cases, PA temperature, amps, volts, watts; then 3 min unkeyed. Go on only if the one before stayed under 50 C:
   a. 30 s: off, full (2).
   b. 60 s: off, full; and 3.600 at the same watts, off (3). The last is what the radio does today.
   c. 110 s: full (1), only if the case had levelled off in b: under 1 C more in its last 15 s. This is a WSPR send.
   If the radio steps down or stops by itself, that is a result: write down when.
1. 28.500 CW, ramp steps 8 to 18: off, half, full (3). Windows left, their drive and level.
3. 18.100 CW, ramp steps 7 to 13: half (1). Full was read by hand; half was not.
7. 28.500 USB, two tones (700 and 1900 Hz, equal), steps 9 and 13, 10 s at most each: off, full (4). Step 20 the same way (2), but only after row 11's first 30 s. 4 to 32 MHz, then 20 kHz wide for the products beside the carrier (IMD3, IMD5).

Then
12. 28.000 CW, step 8, 13.2 V, steady 3 s: half, full (2). At the band's own bias 13.2 V alone doesn't help here yet (-32.8 dBc in your table; 13.6 V does). Do the two together?
2. 29.600 CW, ramp steps 8 to 18: off, half, full (3).
8. 28.500 and 18.100 CW, step 20, 3 s: off, full (4). Harmonics 2 to 5, dBc.
By hand, rows 5 and 6: the image's cap doesn't hold there. Write channel 2 only while keyed, never over twice the band's own value, and read DOR2 as 0 after each unkey.
5. 24.900 CW, ramp steps 7 to 18 (2). Not in the image's table, so channel 2 by hand as in your row 4: the band's own, then 80 m's. 12 m fails today at 12.0 V: -36.2 dBc at step 9 (1.07 W). Does 80 m's value clear it?
6. 50.100 CW, ramp steps 8 to 18 (2), by hand the same way, analyzer on 25.050. The 49.950 line is another fault: note if it moves.
4. 28.500 CW, ramp at 13.8 V: full (1). After every 12.0 V row, and with a lower stop: 40 C on either case. Does the window left move or grow? Amps before the drive too.
11. Heat at step 20, 28.500 CW, 12.0 V, full, as row 10: 30 s, then 60 s (2). Same stops.
9. Watts by step, 28.500 and 18.100 CW, steps 5, 7, 8, 9, 10, 11, 13, 16, 20, 25 with full, about 1 s each (2 key-ups), after the heat rows. If a step reaches 5.0 A, stop there and write it down. The table was read at the bands' own bias.

Pass: every line from 4 to 32 MHz at -43 dBc or lower with a few dB to spare, by the hump's sum, not its 1 kHz peak. You put the hump 5 to 6 dB over the peak, so step 9's -48 dBc at full is about -42 to -43: bias alone may not pass on 10 m.
Rows 0 and 10 say whether it may run at all, 1 and 3 half or full, 7 SSB. If half is as good as full in 1, 3 and 12, run the rows after them with half.
