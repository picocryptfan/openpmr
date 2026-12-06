Post only once updating from the app works reliably (the owner, 6 Dec 2026).

---

OpenPMR: a development update on open firmware for the PMR-171

I have been building open-source firmware for the Guohetec PMR-171, based on UHSDR. The stock firmware locks TX by region and model. Ours doesn't: TX range is a setting (regional, what the filters cover, or wide open), with the SWR trip and other protections on in all three. There is also a Linux desktop app that controls and updates the radio over USB-C.

What works today, on one radio: the screen, spectrum and waterfall, receive audio, a new Settings app, and control from the app.

What doesn't yet: transmit has never been keyed on this firmware. FT8, JS8, RTTY, PSK31 and the other modes are written and tested on a computer, but not on the air. The S-meter reads high and some screens have drawing faults.

Testers are welcome once the code is public. If you have a PMR-171, share photos and describe your problems in the comments, or join the SimpleX group to work with me: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
The source and the plans:
https://github.com/picocryptfan/openpmr
