# vu-open-words: what the texts say once 2 m and 70 cm transmit

28 Dec 2026. The other half of [vu-open.md](vu-open.md): each text that is true today and wrong after a step of `PMR171_VU_OPEN`, with the one to put in its place. Nothing below is in the texts yet, but for section 1. **EDGE** is `VU70_HZ_CHIP` in MHz, read from `vu_bench.h` on the day, never from here; the watts are today's numbers, to be checked the same way. The steps are bits: when a second one opens, its text joins the first's.

## 1. The build picks these by itself
| Reason | As it ships, and with bit 1 | With bit 2 or 4 |
|---|---|---|
| 70 | "TX off: FM only on this band" | "TX off: mode not on this band" |
| 80 | "TX off: 70 cm needs mic audio" | "TX off: needs mic audio here" |
| 76 | "TX off: stray signals, 10/6/2 m" | with bit 2: "TX off: stray signals, 10/6 m" |
| the policy's short 70 | "V/UHF: FM only" | "V/UHF: mode shut" |

**What the user reads on a key-up that stays shut:**

| Where | What | Says |
|---|---|---|
| 2 m, bit 2 off | anything | "stray signals, 10/6/2 m" |
| 2 m, bit 2 on | FM of any kind, CW, AM, data | "mode not on this band" |
| 2 m or 70 cm, sideband open | sideband from the computer or the voice keyer | "needs mic audio here" |
| 70 cm | CW, AM, data, and sideband without bit 4 | 70's words |
| 70 cm from EDGE, bit 1 on | 5 kHz FM; FM from the computer, the voice keyer, APRS or packets | "70 cm: narrow FM only"; 80's words |
| 70 cm from EDGE, bit 1 off | narrow FM | "V/UHF drive not known" |
| 430 MHz to EDGE | FM | "V/UHF drive not known"; with bit 4 "mode not on this band" |

`firmware/test/test_txrefuse.c` holds 70's and 76's words as they ship, `test_txpolicy.c` the short one.

## 2. The app (`web/oproto.js`, and `web/test/oproto.test.js` with it)
The app talks to radios of any version, so its words must fit both.

| Reason | Now | On the day |
|---|---|---|
| 70 | this band keys in FM only for now | any bit: this mode doesn't key on this band in the radio's version |
| 76 | ... a row for 10 m and 6 m, 2 m stays off for now | bit 2: ... a row for 10 m and 6 m. If you are on 2 m, a newer version of the firmware sends there |
| 57 | VHF/UHF drive values not confirmed yet | bit 1: the radio has no measured drive for this frequency. On 70 cm, narrow FM starts at EDGE MHz |
| 80 | 70 cm sends the microphone's sound only: ... | bit 2 or 4: this band sends the microphone's sound only: ... |

## 3. The settings' help
"VHF/UHF: 6 W at most." (Watt protection: `firmware/settings/settings.c`, `web/settings-table.js`) stays true through all three bits. It changes with the higher limits alone: "2 m: 15 W at most, 70 cm: 8 W."

## 4. The manual
| Place | Bit 1 | Bit 2 | Bit 4 |
|---|---|---|---|
| `05-transmitting.md`, line 5 | The radio transmits on HF, on 70 cm in narrow FM, and on 6 m once you allow it. It doesn't transmit on 2 m yet. | ... on 2 m in LSB and USB ... | ... on 70 cm in LSB and USB ... |
| the same, under "2 m and 70 cm" | text A | text B | text C |
| the same, the repeaters' line | FM on 70 cm from EDGE MHz up, and on 10 m and 6 m once you allow it, and not yet on 2 m | as it is | as it is |
| `06-protections.md`, 70, 80 and 81's row | On 70 cm use FM from the microphone with the 2.5 kHz deviation (Settings › Transmit). 2 m doesn't transmit yet. | On 2 m use LSB or USB, from the microphone. | On 70 cm use LSB or USB, from the microphone. |
| `06-protections.md`, 67's row | add: or, on 70 cm, across EDGE MHz | - | - |
| `06-protections.md`, 57 | add: Narrow FM on 70 cm starts at EDGE MHz. | - | - |
| `10-what-it-doesnt-do-yet.md` | 70 cm sends narrow FM alone, from the microphone, from EDGE MHz up. 2 m is receive only. | 2 m sends LSB and USB alone, from the microphone: no FM, CW, AM or data. | 70 cm sends no CW, AM or data. |
| `12-specifications.md`, line 13 | 70 cm: narrow FM, about 3 to 5 W, EDGE to 450 MHz | 2 m: LSB and USB, about 2 to 3.5 W peak | 70 cm: LSB and USB, about 3 to 3.5 W peak |

**Text A (bit 1).** 70 cm transmits in FM from the microphone with the 2.5 kHz deviation, from EDGE to 450 MHz, at about 3 to 5 W. The radio needs about 3 W to see a bad antenna, so it goes no lower: with your watt protection set under that, it says what it needs. The watts on the screen are about right: the true power can be up to three tenths more. From 430 MHz to EDGE it says "V/UHF drive not known", since the least the radio can send there is over its limit. Sound from the computer, the voice keyer or APRS says "70 cm needs mic audio", the 5 kHz deviation "70 cm: narrow FM only", and any other mode "FM only on this band". There is no 1750 Hz tone burst on 70 cm.

**Text B (bit 2).** 2 m (144 to 148 MHz) transmits in LSB and USB from the microphone, at about 2 to 3.5 W on the peaks. The radio needs about 2 W to see a bad antenna. The watts on the screen are about right: the true power can be up to a quarter more. FM, CW, AM and data say "mode not on this band", and sound from the computer or the voice keyer "needs mic audio here". There is no FM on 2 m yet, because the stray signals the radio sends with it are stronger than the original firmware's.

**Text C (bit 4).** 70 cm (430 to 450 MHz) transmits in LSB and USB from the microphone, at about 3 to 3.5 W on the peaks. The true power can be up to three tenths more than the screen shows. If the antenna or the supply is short of what the band needs, the key-up ends with "too little power here". CW, AM and data say "mode not on this band". With bit 1 open too: narrow FM as in text A.

**With two bands open:** Moving the dial from one to the other, or from HF to either, ends a key-up. The SWR sweep is for HF and 6 m only.

## 5. The rest
| Place | On the day |
|---|---|
| `docs/known-issues.md`, 10 | bit 1: 70 cm sends narrow FM only, from the microphone, from EDGE MHz up; 2 m doesn't transmit. Bit 2: 2 m sends LSB and USB only. Bit 4: 70 cm too. Receive works on both |
| `docs/coverage.md`, repeaters | with bit 1, after the second radio's row passes: "keyed on 70 cm FM" |
| `README.md`, each "refused" for VHF and UHF | what the step opens, no more |
| `CHANGELOG.md`, bit 1 | 70 cm transmits in FM from the microphone with the 2.5 kHz deviation, from EDGE to 450 MHz, at about 3 to 5 W. A key-up ends over your SWR trip or your watt protection, and at 6 W whatever the settings. Tried on (which radios). |
| Bit 2 | 2 m transmits in LSB and USB from the microphone, at about 2 to 3.5 W. |
| Bit 4 | 70 cm transmits in LSB and USB from the microphone, at about 3 to 3.5 W. |
| The 1750 Hz burst | The radio makes it in its own sound path, which 70 cm's narrow FM doesn't take. The key says "No tone burst here in narrow FM", the manual's repeater steps say it for 6 m, and text A for 70 cm |
