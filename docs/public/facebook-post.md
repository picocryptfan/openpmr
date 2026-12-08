Ready for test.9, held until the owner's TX tests: the lines marked TX-PENDING settle after them. The owner posts it when they choose.

---

OpenPMR test build 9 is out: open firmware for the Guohetec PMR-171.

TX-PENDING: one or two sentences on transmit, what the key-up tests showed

Since test.6, the last build I posted:
- The S-meter now uses your radio's own calibration. It read 15 to 20 dB high before.
- New apps: ABOUT, GPS, FT8 (calls CQ and answers), TEXT, frequency hopping and APRS (receive only). Picking a mode turns its decoder on and tunes to its usual frequency.
- The radio's own tuner has a short-press on/off and a T on the screen. UHSDR's old menu is gone: everything is in the Settings app.
- The battery voltage shows by the clock, coloured by level, and noise reduction and the power key work.
- JS8 CQ and HB lines go out as JS8Call's own heartbeat frames.

It's an early build, tested on one radio, mine. Most of the new things are built and tested on a computer, not yet seen on the radio or on the air. The known bugs and what isn't tested are on GitHub. Tell me what doesn't work, and I'll fix it and release promptly. If you try it, keep a copy of your stock firmware file first: that's your way back, by USB stick.

Join the SimpleX group and work with me there:
https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

The source, the release and the known bugs:
https://github.com/picocryptfan/openpmr

The OpenPMR group on Facebook:
https://www.facebook.com/share/g/1AQC6XLp1Q/
