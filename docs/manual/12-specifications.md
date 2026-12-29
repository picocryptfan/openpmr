# 12. Specifications

[Manual contents](README.md)

Figures marked "Guohetec" are from its manual, and those marked "datasheet" from its product datasheet of August 2023. We haven't measured either.

## Radio

| Item | Figure |
|---|---|
| Receive range | 100 kHz to 2 GHz (the firmware's tuning limits). Sensitivity: see below |
| Transmit | Amateur bands 160 m to 10 m, and 6 m. 10 m and 6 m are off until you allow them. The Filters and Regional TX ranges don't transmit on 4 m <!-- TX --> |
| 2 m and 70 cm | Receive only for now <!-- TX --> <!-- V/UHF TX: fill in --> |
| Modes | LSB, USB, CW, AM, FM, RTTY, PSK31, FT8, FT4, JS8, WSPR, Olivia, DIGI, NavTex, DSC, Feld Hell, APRS, SSTV, WeFax; broadcast FM receive. No DMR voice yet ([what each does](07-modes-and-apps.md#every-mode)) |
| Antenna sockets | HF up to 74 MHz, BNC; VHF/UHF from 74 to 520 MHz, TNC (datasheet; check yours, as sellers list another HF socket). Which socket serves above 520 MHz is not known |
| Frequency stability | 0.5 ppm from -10 to 60 °C (Guohetec) |
| Power setting | 0.1 to 20 W, or steps 1 to 30 ([Power](05-transmitting.md#power)) <!-- TX --> |
| Weight | under 1.7 kg without the battery pack, under 2.4 kg with it and its accessories (datasheet) |
| Size | 220 x 166 x 50 mm, or 270 x 166 x 50 mm with the battery pack (datasheet) |
| USB | USB-C to a computer (serial and sound), USB-A for a stick or keyboard |

## Power supply and battery

| Item | Figure |
|---|---|
| DC input | 9 to 18 V, protected against reversed polarity (Guohetec) |
| For full power | 13.8 to 15 V able to give 6 A (Guohetec). The datasheet says power is limited at 9 to 12 V and at 15 to 18 V <!-- TX --> |
| Transmit refused | at 5.5 V or less, and at 18 V or more (17.5 V on VHF and UHF) <!-- TX --> |
| Current in receive | 0.25 A at 13.8 V, 0.35 A with full volume and brightness (datasheet, for the stock firmware) |
| Current in transmit | A 12.0 V bench supply held up through HF key-ups drawing up to 2.8 A on one radio. At full power, 5 A at 13.8 V (datasheet) <!-- TX --> |
| Battery | Clip-on pack, 5 Ah at 14.2 V (datasheet), 16.8 V full (Guohetec). Run time is not known |
| Charger | 16.8 V, 3 A, 5.5 x 2.5 mm plug (Guohetec) |

GPS and the electronic compass are options from Guohetec.

## Receive sensitivity

The datasheet's figures, for the stock firmware. Nobody has measured them with OpenPMR.

| Band | SSB and CW, 2.4 kHz | FM, 15 kHz | AM, 6 kHz |
|---|---|---|---|
| 1.8 to 54 MHz | 0.18 µV | 0.5 µV on 10 m, 0.25 µV on 6 m | 2 µV |
| 144 to 148 MHz | 0.25 µV | 0.3 µV | 2 µV |
| 430 to 450 MHz | 0.25 µV | 0.5 µV | 2 µV |

SSB, CW and AM are for a signal 10 dB over the noise, FM for 12 dB.

## Measured transmit power

The most measured on one PMR-171 (board variant 2, power range 1) into a dummy load on a spectrum analyzer, in CW at step 25. Your radio may differ. These are not figures the radio promises, and steps above 25 are not in them. <!-- TX -->

| Band | at 12.0 V | at 13.8 V |
|---|---|---|
| 160 m | 11 W | 13 W |
| 80 m | 14 W | 17 W |
| 60 m (5.3585 MHz) | 18 W | 22 W |
| 40 m | 19 W | 22 W |
| 30 m | 17 W | 21 W |
| 20 m | 15 W | 18 W |
| 17 m | 18 W | 21 W |
| 15 m | 17 W | 21 W |
| 12 m | 19 W | 22 W |
| 10 m | 16 W | 19 W |
| 6 m | not in this measurement | not in this measurement |

<!-- TX -->

The radio's watt limit is 20 W unless you raise it, so it may hold these down ([protections](06-protections.md)). On 80 m the drive is capped. At low steps, some bands put out far less than the step suggests. <!-- TX -->

<!-- source: tools/watts/readings.txt (sets A, B, D, E), firmware/rfpath/rfp_tune.c, firmware/txprotect/txprotect.c, docs/reports/hf-tx-plan.md, Guohetec's manual V2.1, PMR-171 Datasheet v1.0 (1 August 2023) -->
