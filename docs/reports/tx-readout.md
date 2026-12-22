# tx-readout: the watts and SWR as text while transmitting (20 Dec 2026)

Branch `tx-readout`, cut from 7c1348d5, master merged in at 5e72f849 or later. Aram asked for output power and SWR on the screen while transmitting. No radio was used, and nothing here has run on one.

## Before
Nothing blocked the panel in transmit. The main view drew the red "TX" and the 0-25 W bar, but the S units or dBm at the VFO line's right stayed at the last receive value, because `Pmr171MainView_SMeter` returns early in transmit. The SWR was worked out and never drawn. The spectrum is drawn in receive only.

## Now
- In transmit, "16.2 W SWR 1.3" stands in the place of the STEP text and the S label. The other VFO at the line's left, or the TX VFO in split, stays. The strip is untouched.
- The watts are `swrm.fwd_pwr`, the same value the bar and the links take, with one decimal up to 99.9 and whole watts from there. The meter's calibration isn't touched: the figure is as right as the meter is. Until Power meter scale is set for a radio, it can read far under the real output.
- The SWR is `swrm.vswr`, the trimmed value the meters show. The SWR trip uses an untrimmed one that can be higher (`pmr171_meters_glue.c`), so a trip can come while the text is still under the threshold.
- "SWR --" shows when the meters didn't work out an SWR from this reading: too little forward power (`Pmr171Meters_SwrLive`, the meters' own floor), or an invalid reading (the trip's value is NaN, where `swrm.vswr` is held at 1.0). The test is the meters' flag and not the shown watts, so it stays right if the meter's curve or scale changes.
- The text is always 15 characters, drawn over in place, when it changed and at most every 250 ms. It shows the latest result, not a peak, so on SSB it moves with the voice.
- `Pmr171MainView_MeterMode` clears the place once at the key-up and once at the unkey, then the step and the S label draw as on a fresh screen. The other screens (apps, modes, popups) hide it, and it draws again when the main view comes back. All five layouts share these rows.
- `UiDriver_HandleTXMeters` calls it from the main loop's meter state, after the protection block of the same pass, at most 25 times a second. It only reads values.

## Drawing time (worked out, not measured)
At 32 MHz a pixel is 16 bits, 0.5 us. The overhead a glyph (one window, 5 short polled writes) is taken as 30 us, an estimate.

| What | Pixels | Pixel time | Windows | Sum |
|---|---|---|---|---|
| The text, at most 4 times a second | 144 x 17 = 2448 | 1.22 ms | 15, 0.45 ms | 1.7 ms |
| The clear, once at a key-up and once at an unkey | 168 x 20 = 3360 | 1.68 ms | 1, 0.03 ms | 1.7 ms |
| Both in one pass, the worst case | 5808 | 2.90 ms | 16, 0.48 ms | 3.4 ms |

- That is under the 5 ms allowed for a pass. At 4 texts a second it is under 1 % of the main loop's time.
- A key-up no longer draws the STEP text; the sums don't take that off.
- With MENU held at power-on the panel runs at 8 MHz and the pixel time is four times as long: 5.3 ms for a text and 12 ms for the worst pass. That is over 5 ms, and still far under the 250 ms after which a missing SWR result trips.

## Checks
- `test_mainview`: the text at 0 and every tenth of a watt to 99.9, NaN, negative, over range, SWR at its top, and its length and place.
- panelsim: new scenes `txread` and `txreadsplit` (the text in its place with no S label left beside it, the other or the TX VFO kept), and `txback` against `rxback` (the top 80 rows after a key-up the same as with none). `txback` found the "25" of the power scale left on the screen after an unkey, so the scale now clears to the panel's edge.
- The results of the last run are in the pull request.

## To see on a radio
1. Key on a dummy load: the text comes within a tenth of a second and follows the power step, and matches the link's watts.
2. Unkey: STEP and the S label back, nothing left of the text. The same with a popup opened and closed while keyed, and in split.
3. The longest main-loop pass (`pmr171_linkdiag`) keyed, with and without this change.

## Not done
- The PA temperature: another branch adds it to the strip, so a second one was left out. Key-up seconds were left out with it, as their only place is the other VFO's.
- Proposal, a transmit panel over the spectrum. The spectrum and waterfall rows (80 to 223) don't change in transmit, so a panel there could hold large watts, SWR with a bar, the reflected watts, PA temperature, supply volts and the TX timer's seconds left, in the 28 px font. A whole clear is 320 x 144 = 46080 pixels, 23 ms, so it would go in bands of 20 rows (3.2 ms), one a pass, at the key-up and again at the unkey. The fields would then redraw one a pass: a 5-character 28 px field is about 84 x 30 = 2520 pixels, 1.3 ms. It needs its own state for the bands, the scope's repaint at the unkey, and a rule for a short CW key-up (say, only after 500 ms keyed). It should be a setting, as it hides the waterfall's history.
- A short peak hold for SSB's watts.
