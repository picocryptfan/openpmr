# V/UHF bench rows (25 Dec 2026)

**Build it from commit 9f549835f of branch `vu-bench`: `tools/build-uhsdr.sh firmware-pmr171-vubench`. Our own build of it has sha256 `e51729c8d7a8d25a8ca49fb737f0b17aa186c9e4bbe7731059e892021b94fee5`. Use no other commit.** The TX review said yes once its five mends were in; they are. The report is `vu-bench.md` beside this file.

**2 m may give about 11 W with `ch1_shift` at 0, the stock's own values: the stock gave 11.4 W at every setting. Every start puts `ch1_shift` at 2, a quarter on channel 1. The watts at 2 and 1 are not known.**

For @aramder's bench only: PMR-171, board variant 2, the V/UHF port into about 40 dB and the spectrum analyzer, 12.0 V, @aramder there and saying yes to each key-up. Ham bands only: 144.010 to 147.990 and 430.010 to 449.990 MHz.

The firmware holds these by itself: FM only, step 1 only, 2 m off after 1 s, 70 cm off after 3 s (both from the key-up; the RF starts at least 0.2 s into it), 30 s between key-ups. A press at the radio (panel or mic PTT) during the 30 s starts the wait over, so a held one can't key by itself when it ends; a refused press over CAT doesn't (seen on the bench, 25 Dec 2026). A key-up in the wait is refused as "busy" (51). Watt protection acts at 6 W on both bands, and the setting can't raise that.

The image goes on by probe only. Never copy it to a stick: the tools that make a stick refuse it, but the radio's own loader takes any file named `FW-NEW.bin` without a look.

## Before anything is keyed: write each answer down
- [ ] Supply at 12.0 V its cut-off (over-current protection) at about 5.5 A and its current limit above that. A current limit under the cut-off folds the voltage back first and can restart the radio while it's keyed. The stock drew up to 4.58 A. Unkey if the supply reads under 11.5 V.
- [ ] The load's SWR, measured at the radio's end of the cable at 146 MHz and at 440 MHz. The image can't be relied on to see a bad load, so this is the only check of it.
- [ ] The attenuator's rating covers 12 W for 3 s, at 146 and 440 MHz. It read SWR 1.05 and 1.06 there on 25 Dec; its 50 W is the seller's figure.
- [ ] The Watt protection setting, written down: the cap is the smaller of it and 6 W.
- [ ] The attenuator's cable is on the V/UHF port. The dummy load is on the HF port: this image keys HF as usual.
- [ ] VOX off, and no microphone plugged in. So the key-up comes over USB.
- [ ] The analyzer shows the whole span up to the third harmonic, and somebody can reach the supply's switch.

## Before the first key-up, in receive
1. The start-up screen has the amber line "V/UHF bench: keys 2 m and 70 cm", and its version is "V/UHF bench" and a commit. Write the commit down. If either is missing, stop.
2. The list above is all ticked.
3. SWR trip on, TX timer on, power step 1, mode FM, TUNE not used.
4. FM deviation at 2.5 kHz and the sound source set to the microphone, with none plugged in. With 5 kHz, or sound from USB or line in, the key-up is refused with 58.
5. Over SWD, read `pmr171_vub_check[0]` (146.52 MHz) and `[1]` (446 MHz). Byte 15 is 1, and bytes 16 and 17 are the ones given for the band and the range (byte 10).

   The three values are in the group, not here.

   Any other value: stop. The firmware refuses the key-up too (57).
6. `pmr171_vub_knobs` reads FF 02 00 00. The first byte is `pa_level`, the second `ch1_shift`. Set them in receive only, with one-byte writes: a 32-bit write of `pa_level` puts `ch1_shift` at 0, the most 2 m gives. Each is taken at the next key-up and stays until it's written again or the radio restarts. `ch1_shift` works on 2 m only: 2 is the least, a written 1 or 0 gives more, anything else counts as 2. The addresses come from your own build's ELF: `pmr171_vub_knobs`, `pmr171_vub_check`, `pmr171_vub_timer`.
7. A key-up at 143.990 MHz is refused with 57, and one in USB at 146.520 with 70. Nothing on the analyzer in either.

## Before every key-up
Read back, and go on only if all are right: the four bytes of `pmr171_vub_knobs` are the row's; in `pmr171_vub_timer`, `rest_ms` (bytes 4 to 7) is 0 and `cut` (byte 8) is 0; DOR1 and DOR2 are 0 in receive. Before row 3, write down the range too (byte 10 of `pmr171_vub_check[1]`): it says which channel 1 value to expect.

## Rows, one key-up each
For each: watts, supply amps, ADC3 inputs 1 and 2 keyed, DOR1 and DOR2 keyed, the carrier's frequency, the second and third harmonic, how long the RF lasted, and the words on the screen if it ended early.

1. 70 cm, 446.000, both knobs at rest. Pass: one carrier on 446.000, off within 3 s, both DAC values as given in the group. The BK4819's level is 0 here, three under the stock's, so the watts are not known.
2. 2 m, 146.520, `ch1_shift` 2 (read it back first), then 1, then 0. Pass each: one carrier on 146.520, off within 1 s, both DAC values as given in the group. This starts at the lowest of the three. Stop if the analyzer doesn't show the RF gone within 1.1 s of its start. Restart the radio after this row, so `ch1_shift` is 2 again. Go on to the next only if the one before was under 15 W and clean. Clean: compare the harmonics with the stock's in dBm, not dBc, since the carrier is lower here, and look over the whole span for any other signal at each step. The stock only passes through 2 and 1, it never stays there. Over 6 W, Watt protection ends it with "TX OFF: V/UHF CAP, LOWER POWER", about 0.65 s after the drive at 11 W: that is a pass too, so write down the time.
3. 70 cm, 446.000, `pa_level` 1, 2, then 3. Pass: one carrier, and the watts written down for each. 3 is the stock's level there. It stops at the unit's own level, so a higher number changes nothing. On range 0 the stock's 6.8 W is over the 6 W cap, so the last may end early, about 1.15 s after the drive. Restart the radio after this row.
4. Band ends, after a restart, knobs read back as FF 02 00 00: 144.010 and 147.990 with `ch1_shift` at 2, 430.010 and 449.990 with `pa_level` at FF. All four key. 144.000, 148.000, 430.000 and 450.000 are refused with 57.
5. While keyed on 446.000, in the first 2 s, move the dial 5 kHz. Pass: the radio unkeys at once, before its 3 s. On 2 m it would unkey by itself at 1 s, which would prove nothing.
6. Press again 10 s after a key-up. Pass: refused as busy. The press starts the 30 s over.

What could set 2 m's watts in this image: channel 1 (row 2), the BK4819's level (already the lowest; it can only go up, and not past the unit's own, which the stock's reading puts at 0 on 2 m), and channel 2 (no knob). On the stock the power setting did not.

Harmonics: the stock read -47.0 dBc (second) and -64.3 (third) on 2 m, -51.7 and -69.9 on 70 cm. Those are against the stock's carrier: 11.4 W is +40.6 dBm, so -6.4 and -23.7 dBm on 2 m; on 70 cm take the stock's watts of that key-up. Write ours beside them, in dBm. Expander 2 keyed should read bit 3 on 2 m and bit 4 on 70 cm, as the stock did.

Watts from the counts: (count - 60) / 30 on 70 cm, (count - 60) / 51 on 2 m. The second is from one power only, 11.4 W. The watts on the radio's screen are not right on these bands.

## Reflected power is not protected yet
Nothing has measured the reflected detector on V/UHF, so nothing here can be trusted to trip on a bad load. Watt protection reads the forward side only, and acts about 0.65 s into 2 m's 1 s. So the load check is the only real guard: the load must be on and right before every key-up.

**A false SWR trip on 70 cm** looks like this: the key-up starts well, with one clean carrier, and ends by itself about 1.25 s after the drive, with "VSWR-HIGH" on the screen, into the load you measured as good. The forward count is as in the other key-ups, and the reflected count is at or near its rest, 56 to 64. It is no fault of the radio, the load or the cable: our curve reads the forward power there as almost nothing, so the ratio comes out high. Whether this radio does it depends on its own forward trim, which we don't know. Write down both counts and the time, leave the SWR trip on, and wait until we have looked at them. A reflected count well over its rest is not this: check the load. The same words can come up on 2 m near 11 W.

## Later, once the reflected side is measured and the firmware has been reviewed again
7. Watts and counts by step, from step 1 up, stopping at 6 W.
8. The SWR trip and the TX timer, each made to act. How to make the SWR trip act on this bench safely is not worked out yet.

## Stop, and say so in the group
- No carrier, or a carrier on another frequency.
- "TX off: TX switching failed", then every key-up refused with "unkey failed, restart" (55): a write to the BK4819 did not go out. It can happen with nothing broken. Restart the radio, set the knobs again, and try once more; a second time, stop.
- RF lasts past the limit, or anything is left on after the unkey. Take the supply off if RF doesn't stop.
- Over 15 W, the supply over 5 A, or 2 m's RF still there 1.1 s after its start.
- "CARRIER MAY STILL BE ON, TAKE THE SUPPLY OFF": the BK4819 did not take its off command for 2 s. The PA is off, and how strong the rest is at the port is not known. Take the supply off, and write down what the analyzer showed. A restart is not a way out: the BK4819 keeps its state through one until our start-up's soft reset reaches it, over the same bus whose writes just failed.
- PA temperature 50 C or more, or the supply under 11.5 V.
- A row's DAC values differ from the table, or a harmonic is stronger than the stock's by more than 3 dB, in dBm.
- The radio restarts by itself. On any restart while keyed, watch the analyzer: if a carrier stays, take the supply off.
