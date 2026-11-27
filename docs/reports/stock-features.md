# stock-features report

Date 27 Nov 2026. Output: `docs/stock-firmware.md` (180 lines). Sources read: manual V2.1 pages 1-29 (CAT appendix left to `docs/hardware-reference.md`), the network guide, the release history, and strings of V3.7.6 and V3.7.7.

## Counts

- Settings rows in the menu table: 64 (grouped items such as BAS/TRB count once; 21 SET items, 5 ABOUT items are folded into rows). With a UHSDR match: 27. With none: 37.
- Overlap check: no run of 12 words shared with the manual or network guide text.

## Five biggest gaps, stock features UHSDR lacks

1. DMR module support (call types, colour codes, slots, IDs).
2. Frequency hopping (HFSS) with GPS sync, up to 1000 hops/s.
3. Network remote (Ethernet TCP control, UDP audio, cloud pairing) and Bluetooth control and audio (phone apps, wireless FT8, music).
4. Auto-call keyer (4-5 stored CW/RTTY texts with count and delay) and RTTY with USB keyboard.
5. Hardware extras: auto tuner control and tune screen, SWR sweep, fan control, TOT, VOX on USB audio, GPS and compass screens, ALE.

## What the strings show that the manual does not

- The V3.7.7 image is a build of UHSDR ("UHSDR-ForQ900-H7-V6-171" paths): both images carry UHSDR menu text (AGC WDSP, FreeDV, notch, NR, Digital Modes, Factory Reset, Additonal SET, BT_SET, CW_SET, FM_SET), so some UHSDR menus exist in stock but are not in the manual.
- Same-tool diff: V3.7.7 differs from V3.7.6 by an Opus codec (68 Opus strings, none before), "Mic/Line Select", "Software AudioCodec init failed" and the build stamp (29 Jun 2026 against 30 Mar 2026). The image grows 1.13 to 1.37 MB. The 3.7.6 stamp matches the 30 Mar 2026 history entry.
- Bootloader strings: `BOOTLOADER: %s`, SPI flash and EEPROM read errors, "Flash RESET". No image-check rule shows.
- Bluetooth module AT commands (`AT+NAME`, `AT+BAUD`, `AT+VOLUME`), a "CAT Running In Sandbox" item, DHCP and IP strings.
- Note: the earlier V3.7.6 strings file was made with a longer minimum length than the 3.7.7 run; a naive diff of the two shows about 3,600 false additions. Compare with the same tool on both.

## Questions

See doc section 8: defaults and ranges, scanning, power steps, undocumented features (Doppler, ALE, LoRa, Q-CHAT), the cloud dependency, the bootloader check, calibration screens, no V3.7.7 change list, OUT-BAND-EN sense.
