Ready for test.7, held until the owner's TX tests: the lines marked TX settle after them. The owner posts it when they choose.

---

OpenPMR: open firmware for the Guohetec PMR-171, test build 7

I love this radio. The PMR-171 has an incredible amount of potential: HF, 6 m, 2 m and 70 cm in one box, with an SDR inside, small enough to run from a truck or carry on your back. It deserves firmware that does the hardware justice.

The stock firmware is built on UHSDR, an open-source firmware, but its source has never been published. Fixes have been slow and patchy. Some features have never worked and don't look like they ever will. And remote control is moving to the maker's own server, behind a login. I don't want to log in to someone else's server to talk to a radio sitting next to me.

So I'm building OpenPMR: open firmware for the PMR-171, based on UHSDR, and a companion app that controls and updates the radio over its USB-C cable. It's made for field use, from a truck or on your back, controlled from a laptop now and a phone or tablet next. Control stays between you and your radio.

Guohetec may not like what I'm doing. In the end I think it will help them too. A better radio is good for everyone who owns one.

I know I'm criticizing buggy firmware while mine will be buggy at first too. That's where you come in. Tell me what doesn't work for you and what you'd like to see, and I'll fix it and release promptly. This community has been patient with this hardware for years, and it deserves fast, frequent updates and real support.

Where it stands, on my radio, with test build 1.0-beta1-test.7:

Working on the radio, seen on my radio: receive on SSB, AM and FM, the spectrum and waterfall, a Settings app with help text for every setting, and the Linux app connecting, taking control and changing settings. Updating over the USB-C cable works from the app, and installing or going back to stock by USB stick works too.

New in test.7, built and tested on a computer, and on my radio but not yet gone through there: the S-meter now uses the radio's own calibration (it read 15 to 20 dB high in test.6) and the old S-meter no longer draws over other screens; a red power bar while you transmit; battery voltage and seconds by the clock; the power key's short press; noise reduction from the DSP panel and the NR key; two new apps, ABOUT and GPS (I don't know yet if my radio has a GPS module, and without one it says "No GPS data"); and the app lists GitHub releases without a token.

Built and tested on a computer, not yet on the air: FT8 and FT4, JS8 on the radio itself, WSPR, Hellschreiber, NAVTEX and DSC receive, SSTV both ways, weather fax, the CW decoder, keyer, Koch trainer, typed CW and QRSS, APRS with a KISS TNC, satellite passes with Doppler correction, GPS time and grid squares, scanning, the SWR sweep and ATU tuning, CAT and Hamlib, encryption and frequency hopping, contest exchanges, POTA and WWFF spots, repeater directory import, and channel sets for CB, marine, MURS and FRS/GMRS.

Being built now: the rest of the Settings app, RTTY, FreeDATA's data modes, file and email transfer over HF, logging with ADIF, USB audio for your computer, settings and channel backup, and updates with a way back.

Planned: Bluetooth and phone control, an Android app, Windows, the Ethernet remote (yours, not a server's), FreeDV, PSK31, Olivia and the other fldigi modes, CTCSS, DCS and DTMF, DMR and other digital voice, a voice keyer, spoken menus for blind operators, the DX cluster and spotting networks, LoTW and QRZ uploads, and WSJT-X, JS8Call and fldigi over USB audio.

TX isn't locked to a region. Pick your region's bands, what the filters cover, or wide open, with the SWR trip and the other protections on in all of them. Custom regions are coming. test.7 is the first build built to transmit: PTT, CAT and the app key up through the TX rules, with the SWR trip, PA temperature, supply and TX timer checks, and hold `.` sends a carrier for tuning that any key, PTT or 30 seconds ends. The radio's own tuner stays off in this build until its relays are tested. I haven't keyed it on the air yet; that comes next, carefully, with me at the radio. <!-- TX -->

Test build 1.0-beta1-test.7 is out for anyone who wants to try it. The firmware, the Linux app and a tester guide are on the Releases page:
https://github.com/picocryptfan/openpmr/releases
It's an early build, tested on one radio, mine. TX Lock is on in a fresh install until the first transmit tests are done, and the known bugs are listed on GitHub. The S-meter fix isn't checked against a known signal yet. <!-- TX --> Read the tester guide first.

Trying it should be stress free. OpenPMR never touches the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your calibration. If you don't like it, put the stock firmware back by USB stick and your radio comes back the way you left it, settings and all. I've done it both ways on my own radio. Keep a copy of the stock firmware file for your version before you start: that's your way back. Once you're on OpenPMR, the app backs up the radio before every update, and backing up a stock radio from the app is coming.

My radio is a PMR-171 whose main board is marked V4.2, though the stock firmware's About screen calls it hardware V4.0, so don't trust the stock's number to tell you your board version. I only own this one radio. OpenPMR never touches the bootloader, the part that installs firmware from a USB stick, so in theory any of Guohetec's radios on this platform should take the flash and go back to stock without a problem. Theory isn't proof, though. I need hardware compatibility tests on other radios to be sure, and to develop for them properly. If you have a different board version, a Q900 or a TBR-119, tell me what you have, and on anything but a PMR-171 keep to receive for now. If you'd like to lend or donate a radio for testing, I'll gladly take it ;)

It's free to the community. If you find it valuable, give back in any amount or in any way you see fit: time, talent or treasure. Kind words and honest bug reports count too.

If you have a PMR-171, share photos and describe problems in the comments, or join the SimpleX group and work with me there:
https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

The source, the plans and the known bugs:
https://github.com/picocryptfan/openpmr
