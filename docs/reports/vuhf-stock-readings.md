# Stock V/UHF transmit readings

@aramder's bench run of 19 Dec 2026 on the stock V3.7.2 firmware. These are the figures as reported, with his caveats. They are the starting point for our V/UHF power and meter work.

## Setup

- Mode NFM, supply held at 12.0 V while the radio drew 3.9 to 4.4 A, so the supply was not at a 3 A limit in this run.
- V/UHF port into a 40 dB attenuator, then a spectrum analyzer that reads power.
- The attenuator measured 39.90 dB on 2 m and 39.93 dB on 70 cm with the cable left out. The watts below read low by up to about 4 % on 2 m and up to about 7 % on 70 cm (estimated).
- Each power figure is a mean over 100 ms.
- Keyed over the stock CAT command 0x07.
- Earlier the same evening the stock firmware transmitted at 440 MHz into an open port. Both bands still deliver power, so the output stage survived, but there are no earlier watts to compare with. Whether that changed anything is not known.

## Readings

| Band | Frequency | Power setting | Output | DOR1 / DOR2 | ts+0x44 | Supply current |
|---|---|---|---|---|---|---|
| 2 m | 146.520 MHz | every setting | 11.31 to 11.34 W | 0x640 / 0x8C0 | 0.0005 to 0.0100 | 3.9 A |
| 70 cm | 446.000 MHz | low, 1 | 5.60 W | 0x180 / 0x640 | 0.040 | 4.4 A |
| 70 cm | 446.000 MHz | high, 1 | 5.90 W | 0x1C0 / 0x640 | 0.020 | 4.4 A |
| 70 cm | 446.000 MHz | high, 20 | 6.72 W | 0x1C0 / 0x640 | 0.400 | 4.4 A |

- The power setting column is the stock firmware's own power setting: the number is its menu value, where 1 is labelled 1 W, and "low" or "high" is its power range.
- On 2 m FM the power setting does nothing: the output is about 11 W at "1 W" and the same at every setting.
- On 70 cm the first second gave 6.8 W at both low settings. In the high range the setting moved the power by about 14 %, from one key-up for each setting, so warm-up may account for some of that.
- The setting reaches ts+0x44 but not the bias DACs. DOR1 moves only with the range.
- The supply current is one figure for each band: 3.9 A on 2 m and 4.4 A on 70 cm, not one per row.
- Second harmonic: -47.0 dBc on 2 m, -52.0 dBc on 70 cm.
- Cutting the supply while the radio was keyed made the stock firmware forget its frequency and settings.

## Not read

- BK4819 register 0x36.
- The two exp bits.
- ADC3 inputs 1 and 2.

ADC3 is what the V/UHF power meter still needs, so that work stays blocked until those two inputs are read. The DAC fill for V/UHF can start from the DOR values above, once our computed values are compared with them.
