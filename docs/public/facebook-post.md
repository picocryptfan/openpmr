Test build 16, ready to post once the release is published (the download link works only then). The earlier posts are kept below.

---

OpenPMR test build 16 is out for the Guohetec PMR-171.

Read this before you update: make a backup in the app first. From test 14 or older, put test 15 on first, or use a USB stick. The desktop app of tests 13 to 15 doesn't wait for your yes before it writes some firmware files, so update with the browser version or the new app. After the update, check your power before your first transmission.

What it brings: you set power in watts on the bands that have a power table. The radio's own FT8, FT4, JS8, SSTV and other digital sends work whatever "TX audio from" is set to, and plain DIGI sends your computer's sound. The radio can send WSPR beacons by itself and sends Feld Hell. Channel lists for CB, walkie-talkies, marine, weather, aviation and ham radio are built in, by region. Going back to test 15 or 14 keeps your settings and channels. Narrow FM on 10 m now follows the power you set.

Much of this is tested on a computer only, the new digital sends among them. I'd like to hear how your watts compare with a meter, whether your FT8, JS8, DIGI and WSPR get heard, and whether the channel lists are right where you are.

Thank you to Aram (@aramder) for the teardown, the bench measurements and the code reviews. Thank you to @IU1WXY for tracing the stock firmware and notes on its CAT commands.

Test build. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.16
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

OpenPMR test build 15 is out for the Guohetec PMR-171.

Read this before you update: make a backup in the app first. Install this build before the one that comes after it, which test 14 and older can't take over the cable. On test 13 or 14, don't hold TUNE on 20 or 17 m with the radio's own tuner: it tunes at about 9 to 12 W there, more than meant. No harm was seen. Update first. Hold TUNE on a supply of 13.8 V or less. 10 m and 6 m transmit stays off unless you allow it, as before.

What it fixes: AM now transmits properly. FM voice and packets go out at the right width. The radio's own FT8, FT4, JS8, SSTV, Olivia and packet sends go out at full strength, where test 13 and 14 were far too weak. The radio's own tuner now tunes at about 5 W or less. A USB keyboard's F1 no longer transmits.

What it brings: hold TUNE can send about 5 W for an outside automatic tuner, the region band plans are up to date, and PSK31, CW, RTTY, NAVTEX, WSPR and APRS hear weaker stations, as measured on a computer.

AM, an FT8 send and a packet were measured on Aram's bench on earlier builds of this code. I'd like to hear how your AM and FM sound to another station, and whether your packets, FT8 and JS8 get decoded.

Thank you to Aram (@aramder) for the teardown, the bench measurements and the code reviews. Thank you to @IU1WXY for tracing the stock firmware, the emulator, and fixes to receive, FT8, RTTY and channel loading.

Test build. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.15
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 14:

---

OpenPMR test build 14 is out for the Guohetec PMR-171.

Read this before you update: make a backup in the app first. The first start moves your settings, key slots and channels to a new place on the chip and keeps them, so don't switch off during it. If you later go back to test 13 or older, you get your settings from before the move, TX lock included. 10 m and 6 m transmit stays off unless you allow it, as before.

What it fixes: the app's Stop now ends most of what the app didn't start too, such as an A-CALL slot, an APRS packet, VOX or another program's send. JS8Call now keeps the messages you send it with MSG and QUERY.

What it brings: the app's front panel keys work, and it has Tune, VFOs, split, RIT, XIT, scan, preamp and the radio's receive audio over USB. FT8, FT4, JS8 and APRS hear weaker stations, about 4 dB weaker in FT8 and 5 dB in FT4 on a fading signal, and JS8 Slow is now about 1 dB ahead of JS8Call on made-up signals. Those figures were measured on a computer, not on the air.

Known: AM transmits almost no power for now (the fix is in the next build), and steps 1 to 5 give very little on most bands. The radio's own FT8, FT4, JS8, SSTV, Olivia and APRS sends also put out almost nothing, by my reading of the code. I found that just after this release and the fix is under way. Sending from a program on your computer through the radio's USB sound isn't affected. The release notes say what ran on a radio. 2 m and 70 cm TX are still refused.

Thank you to Aram (@aramder) for the teardown, the bench measurements, the code reviews and the review that shaped the new settings store. Thank you to @IU1WXY for tracing the stock firmware, and for the CAT calibration commands.

Test build. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.14
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 13:

OpenPMR test build 13 is out for the Guohetec PMR-171.

Read this before you update: low steps can give more power than in test.11, power range 1 now reaches full power, and if you go back to test.11, expect it to start from its defaults.

What it fixes: the power meter now reads from a measured curve (on one PMR-171, -5 to +6 % of an outside meter from 1 W up, on nine bands), where test.11 read about 1 W at 23 to 25 W. CW now has about the same power as FM. Channels come back in the mode they were saved in, the SWR on 60, 30, 17, 12 and 10 m uses that band's own calibration, and FreeDV 1600 receives properly.

What it brings: you can write and send JS8 on the radio alone, use your logger or WSJT-X through the app, and use VOX with sound from the computer. The app has a new layout for wide windows. Holding TUNE now works the radio's own tuner. It hasn't matched an antenna yet, so leave TUNE alone if you use an external one.

This build doesn't transmit on 10 m or 6 m unless you turn that on in the settings, for a dummy load or tests: the radio can send weaker signals there, away from your frequency, and FM on 10 m puts out about 15 W or more at any step. Much of this build is tested on a computer only, and the release notes say what ran on a radio. 2 m and 70 cm TX are still refused.

Thank you to Aram (@aramder) for the teardown, the bench measurements, the code reviews, and the watts and SWR on screen, FT8 and JS8 after midnight and the channel tone order. Thank you to @IU1WXY for tracing the stock firmware, and for the CAT reference level, the FM tone burst, the parameter report and the SWR calibration on five bands.

Test build. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.13
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 11:

Test build 11. The test.10 post is kept below.

---

OpenPMR test build 11 is out for the Guohetec PMR-171. The main finding: the radio puts out far more power than its own meter says.

On 40 m in FM at full power, my tuner's meter read 23 to 25 W while the radio read about 1 W. Test.11 adds a Power meter scale setting (Settings › Transmit) so you can match the radio's meter to an outside one. Until you set it, the watt limit and the SWR trip act on the low reading.

Also new: CW transmits (about 10 W on 40 m so far, cause not found), R/X gives RIT and XIT, SPLIT works, the PA key's panel holds the power and limit settings, FT8 and FT4 send free text right, the digital modes work on LSB as well as USB, and the web and desktop apps start again. Most of it is tested on a computer only; the release notes say which parts ran on the radio. 2 m and 70 cm TX are still refused.

If you have a wattmeter: on 40 m FM, key for 3 seconds at steps 5, 10, 15 and 25, and send me your meter's watts and the radio's reading each time.

Aram (aramder on GitHub) is joining OpenPMR as a regular developer. I'm super excited and grateful to have them. Their transmit findings from their own radio already helped with this build.

Test build, one radio, mine. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.11
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 10:

Test build 10, published 10 Dec 2026; the link works. The owner posts it when they choose. The test.9 post is kept below.

---

OpenPMR test build 10 is out for the Guohetec PMR-171. Its main job is to find out whether one change fixes HF.

A tester's radio on test.9 drew current on HF with no power out. The newer stock firmware doesn't raise the V/UHF transmit line when the mic's PTT is pressed on HF. Test.9 did. Test.10 doesn't. I haven't keyed it on a radio yet, so I don't know if it fixes anything.

Also new: the PA key sets the real power step, USB control needs no question on the radio (on USB only), every decoder can be picked from the app, and setting modes by CAT and the app is fixed. CW, VHF and UHF TX are still refused.

If you have a current meter and a wattmeter: turn TX Lock off, then on 40 m, power step 25, key by the mic's PTT for 2 or 3 seconds, and send me the supply current and the watts.

Test build, one radio, mine. Keep your stock FW-NEW.bin.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.10
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 9:

Test build 9, ready to post. The owner posts it when they choose. The test.8 post is kept below.

---

OpenPMR test build 9 is out for the Guohetec PMR-171. It puts out RF on HF for the first time.

In test key-ups on 40 m (FM and USB), full power gave about 1.2 to 1.3 W by the radio's own meter. The stock firmware gave about 21 W on my meter. That gap is a known bug, and I haven't found the cause. Other HF bands aren't tried, and 2 m and 70 cm are refused for now. The release build itself keyed cleanly on 40 m in USB and FM at a low power step.

Also new, tested on a computer only: a power step for each channel, and a GPS compass.

I need testers with an outside power or SWR meter. Turn TX Lock off, start at power step 1, and go up one step at a time only while the SWR stays low, never above what your antenna and meter are rated for. Send me the band, frequency, mode, step, the meter's watts and SWR, which meter, and what the radio's own meter showed.

Test build, one radio, mine. Keep your stock FW-NEW.bin. After installing over the stock firmware, turn the radio off and on once before use.

Download: https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.9
SimpleX group: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
GitHub: https://github.com/picocryptfan/openpmr
Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

---

Earlier post, test build 8:

Ready for test.8, held until the owner's TX tests: the lines marked TX settle after them. The owner posts it when they choose.

---

OpenPMR: open firmware for the Guohetec PMR-171, test build 8

I love this radio. The PMR-171 has an incredible amount of potential: HF, 6 m, 2 m and 70 cm in one box, with an SDR inside, small enough to run from a truck or carry on your back. It deserves firmware that does the hardware justice.

The stock firmware is built on UHSDR, an open-source firmware, but its source has never been published. Fixes have been slow and patchy. Some features have never worked and don't look like they ever will. And remote control is moving to the maker's own server, behind a login. I don't want to log in to someone else's server to talk to a radio sitting next to me.

So I'm building OpenPMR: open firmware for the PMR-171, based on UHSDR, and a companion app that controls and updates the radio over its USB-C cable. It's made for field use, from a truck or on your back, controlled from a laptop now and a phone or tablet next. Control stays between you and your radio.

Guohetec may not like what I'm doing. In the end I think it will help them too. A better radio is good for everyone who owns one.

I know I'm criticizing buggy firmware while mine will be buggy at first too. That's where you come in. Tell me what doesn't work for you and what you'd like to see, and I'll fix it and release promptly. This community has been patient with this hardware for years, and it deserves fast, frequent updates and real support.

Where it stands, on my radio, with test build 1.0-beta1-test.8:

Working on the radio, seen on my radio: receive on SSB, AM and FM, the spectrum and waterfall, a Settings app with help text for every setting, and the Linux app connecting, taking control and changing settings. Updating over the USB-C cable works from the app, and installing or going back to stock by USB stick works too.

Carried over from test.7, built and tested on a computer, not yet gone through on my radio: the S-meter on the radio's own calibration (it read 15 to 20 dB high in test.6), a red power bar while you transmit, battery voltage and seconds by the clock, noise reduction from the DSP panel and the NR key, and the ABOUT and GPS apps (I don't know yet if my radio has a GPS module, and without one it says "No GPS data").

New in test.8, built and tested on a computer, not yet seen on my radio: picking a mode turns its decoder on and tunes to its usual frequency (FT8 on 7.074 MHz, JS8 on 7.078 MHz, FT8 on 70 cm at 432.174 MHz); an APRS tile that lists the stations it hears, receive only; a frequency hopping tile; a TEXT tile; the Links and Radio settings moved into the Settings app; a scope and waterfall drawn by OpenPMR's own code; a question at start-up on a radio that isn't a PMR-171; and short TUNE switching the radio's tuner on and off with a T on the screen. I looked for the extra memory chip on the radio and found none answering, and there's a fix for how the radio sets up its BK4819 chip after the screen draws, also unchecked on the radio.

Built and tested on a computer, not yet on the air: FT8 and FT4, JS8 on the radio itself, WSPR, Hellschreiber, NAVTEX and DSC receive, SSTV both ways, weather fax, the CW decoder, keyer, Koch trainer, typed CW and QRSS, APRS with a KISS TNC, satellite passes with Doppler correction, GPS time and grid squares, scanning, the SWR sweep and ATU tuning, CAT and Hamlib, encryption and frequency hopping, contest exchanges, POTA and WWFF spots, repeater directory import, and channel sets for CB, marine, MURS and FRS/GMRS.

Being built now: the rest of the Settings app, RTTY, FreeDATA's data modes, file and email transfer over HF, logging with ADIF, USB audio for your computer, settings and channel backup, and updates with a way back.

Planned: Bluetooth and phone control, an Android app, Windows, the Ethernet remote (yours, not a server's), FreeDV, PSK31, Olivia and the other fldigi modes, CTCSS, DCS and DTMF, DMR and other digital voice, a voice keyer, spoken menus for blind operators, the DX cluster and spotting networks, LoTW and QRZ uploads, and WSJT-X, JS8Call and fldigi over USB audio.

TX isn't locked to a region, and the SWR trip and the other protections stay on. Custom regions are coming. test.7 was the first build built to transmit, and test.8 still is: PTT, CAT and the app key up through the TX rules, with the SWR trip, PA temperature, supply and TX timer checks, and hold `.` sends a carrier for tuning that any key, PTT or 30 seconds ends. The SWR trip's lowest setting is 2, with no off. Short TUNE switches the radio's own tuner on and off, but its relays are untested, so holding TUNE says the tune is held off. I haven't keyed it on the air yet; that comes next, carefully, with me at the radio. <!-- TX -->

Test build 1.0-beta1-test.8 is out for anyone who wants to try it. The firmware, the Linux app and a tester guide are on the Releases page:
https://github.com/picocryptfan/openpmr/releases
It's an early build, tested on one radio, mine. TX Lock is on in a fresh install until the first transmit tests are done, and the known bugs are listed on GitHub. The S-meter fix isn't checked against a known signal yet. <!-- TX --> Read the tester guide first.

Trying it should be stress free. OpenPMR never touches the part of the radio's memory where the stock firmware keeps your channels and settings, or the chip that holds your calibration. If you don't like it, put the stock firmware back by USB stick and your radio comes back the way you left it, settings and all. I've done it both ways on my own radio. Keep a copy of the stock firmware file for your version before you start: that's your way back. Once you're on OpenPMR, the app backs up the radio before every update, and backing up a stock radio from the app is coming.

My radio is a PMR-171 whose main board is marked V4.2, though the stock firmware's About screen calls it hardware V4.0, so don't trust the stock's number to tell you your board version. I only own this one radio. OpenPMR never touches the bootloader, the part that installs firmware from a USB stick, so in theory any of Guohetec's radios on this platform should take the flash and go back to stock without a problem. Theory isn't proof, though. I need hardware compatibility tests on other radios to be sure, and to develop for them properly. If you have a different board version, a Q900 or a TBR-119, tell me what you have, and on anything but a PMR-171 keep to receive for now. If you'd like to lend or donate a radio for testing, I'll gladly take it ;)

It's free to the community. If you find it valuable, give back in any amount or in any way you see fit: time, talent or treasure. Kind words and honest bug reports count too.

If you have a PMR-171, share photos and describe problems in the comments, or join the SimpleX group and work with me there:
https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50

The source, the plans and the known bugs:
https://github.com/picocryptfan/openpmr

The OpenPMR group on Facebook:
https://www.facebook.com/share/g/1AQC6XLp1Q/
