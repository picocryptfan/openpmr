# 1. Before you start

## What OpenPMR is

OpenPMR is open-source firmware for the Guohetec PMR-171 HF/VHF/UHF transceiver, with a companion app that controls and updates the radio over its USB-C cable. It is built on UHSDR and licensed GPLv3 or later. The source of each build is published with it.

<!-- source: README.md -->

## Where it runs

The PMR-171 only. The Q900 and TBR-119 share the hardware family, and the firmware keeps its model-specific parts in tables keyed by model, but neither radio has been tried and the tables for them aren't shipped. On either, use receive only.

On a radio that isn't a PMR-171, the radio asks at start-up: "Is this radio a PMR-171?", showing the model it has saved. Turn the knob to pick, press MENU or the knob to answer. If you say no, it asks "Enable TX at your own risk?". Both questions start on No, so two presses leave the radio receive only. The answer is kept in Settings › System › Model check.

<!-- source: README.md, docs/tester-guide.md, docs/public/release-notes-test11.md, docs/settings-app.md -->

## What you need

- The radio, charged. A power cut part way through an update leaves no working firmware. An update needs 11.0 V or more, from the battery or a 12 V supply.
- Stock V3.6.0 or later on the radio now. Guohetec says versions below V3.6.0 kept the factory data differently. OpenPMR hasn't been tried over one, so don't install it over one yet.
- A copy of the stock `FW-NEW.bin` for the version your radio runs now. That file is your way back. It belongs to Guohetec and isn't in this project.
- A USB stick for the first install: the one that came with the radio. Only that stick has been tried so far; another must be FAT32, 8 GB or less (see the install chapter).
- For transmitting: an antenna matched for the band, or a dummy load, the safest load for a first test. Never key up with neither connected.
- For the app: a computer with Chrome, Chromium or Edge, and a USB-C cable to the radio.

<!-- source: docs/tester-guide.md, README.md, docs/install.md -->

## What OpenPMR keeps from your radio

OpenPMR never writes where the stock firmware keeps your channels and settings, and never writes the chip that holds your radio's calibration. It never touches the bootloader, the stock's small program at the start of the flash that installs `FW-NEW.bin` from a USB stick. So the stick stays a way back to stock.

OpenPMR copies your stock channels into its own store once, at the first start. It keeps its own settings and channels in separate flash sectors.

<!-- source: README.md, docs/install.md -->

## Test builds

These are early test builds, buggy at first. Each build's own list of what changed is in the CHANGELOG, and the release notes say what was seen on a radio. This manual describes what is merged on `master` on 20 Dec 2026, the code the next firmware build (test.13, the 1.0 candidate) is made from. test.11 is the last firmware build out; test.12 was an app-only build. Where a feature came after test.11, its chapter says so. If you find a difference, tell the project (see [chapter 9](09-troubleshooting.md)).

Every feature in this manual carries one of these states: works, built, in part, coming or later. The table is in the [contents page](README.md). [Chapter 10](10-what-it-doesnt-do-yet.md) lists what is missing in one place.

<!-- source: README.md, docs/public/release-notes-test11.md -->

## TX lock

OpenPMR has a TX lock setting. It is off by default in a release. The test builds, test.11 included, start with it on when the radio has no TX lock setting saved, so the radio won't transmit until you turn it off. On `master` the release header still sets that default to on for a tester build (`pmr171_release.h`, 20 Dec 2026). A radio that has the setting saved keeps it. [Chapter 5](05-transmitting.md) says how to turn it on and off.

<!-- source: README.md, docs/public/release-notes-test11.md, uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h, CHANGELOG.md -->
