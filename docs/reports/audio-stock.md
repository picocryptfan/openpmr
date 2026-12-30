# audio-stock: the stock's receive audio by ear, the baseline ours must beat

A session at the radio with the owner, 30 Nov 2026 from about 15:35 UTC, on the stock firmware. Each line is what the owner heard, in their words where given. Controls and ranges: `docs/reports/rx-panels.md`.

## Settings found at the start

- RF panel: RFG 50 (default 40), IFG 40 (shown as the AGC threshold + 20, so 20, the default), SQL 1, AGC OFF (default III), AMP A.
- AF panel: SVOL 30, the maximum (default 16), BAS 2, TRB 0 (the defaults).
- Earlier (15:0x-15:2x): NB and NR had been changed since the night before and FT8 heard few stations until they were set back; NB "seems to do nothing"; NR "sounds underwater everywhere"; PEAK unclear.
- AGC off with the volume at maximum: every station's loudness follows its strength, so weak ones need the full volume and strong ones blast. For the tests the baseline is AGC III and the volume at a comfortable level.

## Tests
1. **Filter width (BW), SSB voice:** "800_3.1 seems the nicest"; just below it "it begins to sound muffled like underwater". 800_3.7 also liked, "but it brings in band noise"; "any higher it just gets louder with noise". For ours: the narrower filters must not sound muffled or watery (filter shape and ringing to check), and a width between 3.1 and 3.7 kHz is worth having. Later, during the IFG test: "I take it back 650_3.2 is best". The two numbers in a stock BW label are the filter's passband edges, low cut then high cut (`docs/stock-firmware.md` § 3, Filters): read in Hz below 1000 (`250_550`, `300_600`) and in kHz with a `k` at or above it (`800_3.1k`, `1.0k_4.6k`); a lone number is the width alone (`2.5k`, and the two-sided FM widths `7.2k`). Static V3.7.7: the labels are literal strings in the image.
2. **AGC, SSB voice at 800_3.1:** "AGC 3 definitely made things louder" than OFF. Of I-V on the same station: "3 seems the best" (the default). For ours: a default that matches III, and pumping and attack thumps still to check by ear against the stock.
3. **IFG (the AGC threshold, shown +20), AGC III, 650_3.2:** best at 25 shown (a threshold of 5; the default shows 40): "25 sounds best. Best signal to noise sound. Louder voice, less static. Above static begins to take over." For ours: a lower AGC threshold default than the stock's, and the IFG scale explained on screen.
4. **RFG, AMP A, IFG 25, AGC III, 650_3.2:** "54 is best" (the stock's default is 40). There is no automatic RFG: the "A" beside the range in `rx-panels.md` is the AMP setting (0-100 step 2 with AMP A, 0-48 step 1 with AMP B); my test text had it wrong.
5. **AMP A against B:** "A at 16 svol is quiet the voice for me is just too low to understand. B is a lot louder with more noise." Compared again at the same loudness below.
6. **Same loudness:** "30 svol and amp A is the closest I can get to b for loudness. The weaker stations are just under comfortable while s3-5 goes between comfortable to just a bit too loud." So on AMP A the volume runs out at its maximum, and AGC III still leaves weak and S3-5 stations at different levels. For ours: more audio gain at the top of the volume range, and AGC that levels weak and middling stations closer together.
   Clarity at the same loudness: "A is better. B has way more noise. A needs more svol without changing rfg and ifg." For ours: AMP A as the default, with the extra audio gain in the volume control, not in RF or IF gain.
7. **HVOL, SVOL 30, AMP A:** "50 is pretty much the best volume. It increases up to 64, then 66-80 there is no sound." So at the default of 73 in `rx-panels.md` the speaker would be silent; what HVOL was set to before this test wasn't noted. This matches the stock's speaker amp switch (`rx-panels.md`, AF › SVOL: amp mode 1 if HVOL ≤ 65, else mode 2). Mode 2 is silent here. For ours: trace the speaker amp's modes before using mode 2, and keep the loudness gain in software, where it can't mute the speaker.
   Then: 64 is "no distortion just louder" than 50. "But h vol needs to be able to get less loud. Booming stations are too loud and hvol can't go lower" (50 is its bottom). With SVOL 30 needed for weak stations, strong ones are too loud: for ours, a volume range wider at both ends, and AGC that brings strong stations down to the weak ones' level.
8. **Tone (BAS, TRB):** bass "-10 base sounds tinny. 0 is good but +10 is good too"; treble "I like 6 and 10". For ours: bass and treble defaults nearer 0-10 and 6-10 than the stock's 2 and 0, tried again on our audio chain.
9. **NR (NR_SD sweep), weak voice:** "Nr max has the least background noise but the voices sound far away and echoy." That matches the earlier "underwater everywhere". For ours: a spectral NR (roadmap 14) judged on whether it lowers hiss without the far-away echo sound.
   NR to leave on: "6-8 steps back from max nb sounds best", meaning NR ("Sorry I'm on noise reduction not nb"); the NR_SD step size is not traced. "With svol at 15 you don't hear the watery noise but the voices are a little weak": the watery sound is heard at higher volume. For ours: NR artefacts must stay inaudible at full volume, not only at low volume.
10. **NB:** "No clicks" on the band at the time, so NB was not tested; it needs impulse noise (power lines, lightning, an appliance) or the recorded-noise test in roadmap 14.
11. **PEAK on CW:** skipped by the owner ("Skip for now"); still to do, with the notch.
12. **FM squelch and audio:** skipped by the owner ("Skip for now").

## Still to test on the stock

PEAK on CW and the notch (11), FM squelch and audio (12), NB on real impulse noise (10). The session ended about 17:00 UTC 30 Nov 2026.
