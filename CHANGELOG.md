# Changelog

## 1.0-beta1-test.2 - 2026-12-05

The second build for testers, not a release. TX Lock is on in this build. Changes since test.1:

- USB-C: the radio no longer freezes when a computer connects, and replies longer than 64 bytes no longer stop the port.
- The app keeps its link open (it pings the radio), and a screen error in the app no longer drops the link.
- The radio's scope and waterfall no longer flash while the app is connected.
- The fan stays off at start-up until the PA temperature is read; it still runs in TX and runs full if the sensor fails.
- Updating by cable: one guided flow in the app, the firmware built in, the backup made and kept by itself.
- The radio's "update firmware?" question is a page of its own, in plain words, and stays on top until answered.
- FreeDV's text no longer draws over the mode list or stays on screen in other modes; the boot screen stays 2 s.
- A watchdog restarts the radio by itself if its main loop ever stalls.
- The Regional TX range also covers the region's CB, marine, MURS, FRS/GMRS and PMR446 channels.
- Channel sets: CB, marine VHF, MURS, FRS/GMRS and 2 m and 70 cm calling channels by region, loaded at first start.

## 1.0-beta1-test.1 - 2026-12-04

The first build for testers, not a release. The tester guide that comes with it says what it holds, how to install it, how to go back to the stock firmware, and the known issues. TX Lock is on in this build.
