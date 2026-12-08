# Development

Tools and records for people working on OpenPMR. You don't need anything here to use the radio.

## Who it's for

- Developers of OpenPMR, or of firmware for these radios.
- Owners of a PMR-171, TBR-119 or Q900 who are willing to send us a hardware dump.
- Anyone wondering why a setting is missing from the app or the radio's menu.

## Hidden settings

[hidden-settings.md](hidden-settings.md) lists every setting the firmware hides, holds back or removes, and why. It has three sections:

- Held: changing the setting is risky, for example the PA bias or the power sensor calibration. The store keeps whatever was saved or imported, and no row in the settings app, panel or link changes it.
- Removed: nothing uses the setting, or it was dropped.
- Internal: the firmware keeps the value itself, so it isn't a setting.

Each entry says what the setting does and where its value comes from now. Where something isn't known, the list says so and what would settle it. `tools/settings-rows-check.py` checks the list against the code, so it stays true.

## Hardware dump

[hw-dump/](hw-dump/) holds `hw_dump.py`, a read-only script that reads a radio's flash, RAM, system memory and registers over SWD. We ask because these radios differ in board revision, chip revision and stock firmware build, and OpenPMR has to run on all of them. The script writes a short summary that tells those apart.

You need an ST-Link V2, an opened radio, Python 3 and openocd. It has run on one radio, the project's own PMR-171, on Linux. macOS and Windows haven't been tried. [hw-dump/README.md](hw-dump/README.md) has the wiring, the steps and what to check on the radio first. [hw-dump/design.md](hw-dump/design.md) says what it reads and why.

The script also saves a full dump in a private folder on your computer. It holds your radio's firmware, its calibration and your settings. Keep it and don't post it. Send only `summary.md`, through the "Hardware dump" issue form.
