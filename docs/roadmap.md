# Roadmap

Current as of 27 Nov 2026 19:06 UTC. **Proposal from the coordinator, waiting on the owner's OK** (`STATUS.md` Waiting on me). Once approved it wins over older plans, the handoff's six steps included. This is the project's one numbered to-do list; the status file points here.

Goal, in the owner's words: "fully open-source firmware for this radio ... based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default", and of the stock firmware, "we will emulate the functionality, and make heavy improvements." TX lock and region lock are settings, off by default; TX always stays inside what the filters and PA cover.

Releases are private builds until the owner says otherwise. Each one builds on the one before.

| release | what it proves | items | needs from the owner |
|---|---|---|---|
| done | UHSDR H7 builds; CAT and channel modules wired in; stock features listed; flash layout and guard | `docs/reports/` | |
| 0.1 boots | our firmware runs on the radio, shows its screen, reads its keys; stock restore proven | 1-9 | device hours; OK for each flash write; board photos |
| 0.2 receives | receive on every band the stock covers, audio out, CAT over USB | 10-16 | device hours |
| 0.3 transmits | TX inside the filter and PA bound, with protection and the opt-in locks | 17-22 | a 50 ohm dummy load rated 20 W or more; present for TX tests |
| 0.4 stock parity | every stock feature has a place in ours | 23-29 | which stock features to drop, if any |
| 0.5 improvements | the "heavy improvements" | 30-34 | pick from the proposals |
| 1.0 public | a release others can use | 35 | your word (`LAUNCH.md`) |
| later | | 36-39 | |

## 0.1 boots

1. Pin map from the stock image, TX-side pins marked for an SWD check. Running: `docs/briefs/pin-map.md`.
2. Identify the board's chips: RF transceiver and synthesizer, audio codec, PA control, display controller, Ethernet PHY. From the stock image's SPI and I2C traffic, and from board photos. The RF chain is the biggest unknown: UHSDR expects a different front end, so receive hinges on this.
3. Does the stock bootloader check the app before jumping to it (gap 7)? From the image first; the first boot settles it.
4. Restore drill over SWD: write the stock app from the backup back to sectors 1-9, verify it, and boot it. Proves the way back before anything new goes in.
5. First boot: our image with TX compiled out, a heartbeat counter read over SWD, then a restore.
6. Clocks and power: the crystal and clock tree the stock uses, any power-hold line, battery voltage.
7. Display: the driver for the fitted controller, UHSDR's screens laid out for it.
8. Keys, encoders and the power button.
9. A scripted SWD runner: flash, verify, read state, restore, one call per test row.

## 0.2 receives

10. RF receive chain: synthesizer, mixer or transceiver chip, band and filter switching, attenuator, preamp.
11. IQ in over SAI2/3, audio out over the SAI1 codec, speaker and headphone.
12. The unit's calibration from sectors 14-15, read-only: work out its format (gap 8).
13. Meters: S-meter, battery, PA temperature.
14. CAT over USB-C with `firmware/cat`, channel memories with `firmware/channel`; the stock PC software works unchanged.
15. USB audio.
16. Coverage 100 kHz-2 GHz and the stock receive modes, WFM included.

## 0.3 transmits

17. The TX bound table: what the filters and PA actually cover. Not a setting.
18. PTT from mic, key, CAT and VOX; TX/RX switching; PA enable and bias; the real power steps (gap 3).
19. Protection: high SWR, PA temperature, low battery, TOT.
20. TX lock and region lock settings, off by default (gap 10 for the stock's sense).
21. Built-in tuner (160-4 m) and the VSWR sweep.
22. TX tests into a dummy load, scripted, with the owner present.

## 0.4 stock parity

23. The 37 stock settings with no UHSDR match (`docs/stock-firmware.md` §3), one brief per group; defaults and ranges from the image (gaps 1, 2).
24. Ethernet and network remote over the LAN only (gap 6). The WaveLink cloud is not planned.
25. Bluetooth module and the phone app's protocol.
26. GPS and compass, once confirmed fitted.
27. Split, RIT/XIT, repeater tones, mic/line select, FT8 and RTTY data paths, RTTY from a USB keyboard.
28. Updates by USB stick through the stock bootloader (`FW-NEW.bin`).
29. The stock's listed-but-undescribed features (gap 5): find which exist, then decide.

## 0.5 improvements (proposals: the owner picks)

30. Memory and band scanning (the stock has none, gap 4).
31. FreeDV digital voice and UHSDR's other DSP that the stock left out.
32. A wider, faster spectrum and waterfall.
33. Open, documented CAT and LAN protocols, with the `pmr171/` host library.
34. Settings and channel backup to a USB stick.

## 1.0 public

35. Release checklist (`RELEASE.md`), source with every binary (GPLv3), on the owner's word only.

## Later

36. DMR, once the add-on module and its UART are found.
37. Q900 support, if a unit is available to test.
38. Our own bootloader in place of the stock one: only if the stock one blocks something; a bad one can brick the radio.
39. Make `uhsdr/` a submodule of this repository.

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026): when the owner raises them.
