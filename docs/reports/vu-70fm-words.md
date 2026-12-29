# vu-70fm-words: the texts for the day 70 cm FM opens

29 Dec 2026. Bit 1 of `PMR171_VU_OPEN` alone, with 435 MHz in. It takes the place of bit 1's column in [vu-open-words.md](vu-open-words.md). **None of it is in the manual, the app or the changelog yet**: until the switch is on, today's texts are the true ones. **LEAST** is `VU70_CHIP_LEAST_W`, rounded up to a whole watt, from bench row 13: 3 W if it comes out as expected (2.3).

The build changes no words by itself at bit 1.

## The manual
| Place | Text |
|---|---|
| `05-transmitting.md`, line 5, the first two sentences | The radio transmits on HF, on 70 cm in narrow FM, and on 6 m once you allow it. It doesn't transmit on 2 m yet. |
| `05-transmitting.md`, under "2 m and 70 cm" | the text below |
| `05-transmitting.md`, the repeaters' line | OpenPMR transmits FM on 70 cm from 435 MHz up, and on 10 m and 6 m once you allow it, and not yet on 2 m, so there you can set a repeater up and listen. |
| `06-protections.md`, "FM only on this band" and its two neighbours | On 70 cm use FM from the microphone with the 2.5 kHz deviation (Settings › Transmit). 2 m doesn't transmit yet. |
| `06-protections.md`, "meter not ready, wait" | take out "For the day 2 m or 70 cm transmits." |
| `06-protections.md`, "over the V/UHF limit" (new row) | The power reached 6 W, the most the radio sends on 70 cm. Set a lower power. From 435 to about 437 MHz it may be at its lowest already on a supply over 14 V: go up the band, or lower the supply. |
| `06-protections.md`, "pick a region first" | add: On 70 cm the radio also needs an ITU region, whatever the TX range. |
| `06-protections.md`, "FM path changes here" | While keyed in FM you tuned across 30 MHz, or on 70 cm across 435 MHz, or between HF, 2 m and 70 cm. Key again. |
| `06-protections.md`, "V/UHF drive not known" | add: Narrow FM on 70 cm starts at 435 MHz. |
| `10-what-it-doesnt-do-yet.md` | 70 cm sends narrow FM alone, from the microphone, from 435 MHz up. 2 m is receive only. |
| `12-specifications.md`, 2 m and 70 cm | 70 cm: narrow FM, about 3 to 5 W, 435 to 450 MHz. 2 m: receive only for now |

**Under "2 m and 70 cm":**

> 70 cm transmits in FM from the microphone with the 2.5 kHz deviation, from 435 to 450 MHz, at about 3 to 5 W. The most depends on the frequency: about 4.8 W at 435 MHz, 3.5 W at 440, 3.9 W at 446 and 2.9 W at 450, read on one radio at 12.0 V. The watts on the screen are for that supply, and the true power can be up to three tenths more. A higher supply changes them, mostly to a little more. Around 446 MHz it can be less: above 12.8 V a setting of 3.9 W sends about 2.4 to 2.9 W.
>
> The radio needs about LEAST W to see a bad antenna, so it goes no lower. With your watt protection set under what goes out there, a key-up is refused and says both figures, for example "watt limit 2W, needs 3W". At 6 W a key-up ends, whatever the settings.
>
> From 430 to 435 MHz the least the radio can send is too near that 6 W, so a PTT there says "V/UHF drive not known". Sound from the computer, the voice keyer or APRS says "70 cm needs mic audio", the 5 kHz deviation "70 cm: narrow FM only", and any other mode "FM only on this band". There is no 1750 Hz tone burst on 70 cm.
>
> 2 m is receive only for now. A PTT there says "TX off: stray signals, 10/6/2 m", and no setting opens that band.

## The app (`web/oproto.js`, with `web/test/oproto.test.js`)
Its words must fit radios of any version.

| Reason | Text |
|---|---|
| 57 | the radio has no measured drive for this frequency. On 70 cm, narrow FM starts at 435 MHz |
| 70 | this mode doesn't key on this band in the radio's version |
| 76, 80 | as they are |

## The rest
| Place | Text |
|---|---|
| `docs/known-issues.md`, 10 | 70 cm sends narrow FM only, from the microphone, from 435 MHz up. 2 m doesn't transmit. Receive works on both |
| `README.md`, each line that says VHF and UHF TX is refused | 2 m is refused, and so is 70 cm but for narrow FM from the microphone from 435 MHz up |
| `docs/coverage.md`, repeaters | after the second radio's row passes: keyed on 70 cm FM |
| `CHANGELOG.md` | 70 cm transmits in FM from the microphone with the 2.5 kHz deviation, from 435 to 450 MHz, at about 3 to 5 W. A key-up ends over your SWR trip or your watt protection, and at 6 W whatever the settings. Tried on (which radios). |
| The settings' help, "VHF/UHF: 6 W at most." | stays |

**To check on the day:** the watts by frequency against rows O2 and O7, and LEAST against `vu_bench.h`. Then `grep -n '70 cm' docs/manual/*.md README.md docs/known-issues.md`, for a line added since.
