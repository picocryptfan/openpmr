# OpenPMR 1.0-beta1-test.19

Open firmware for the Guohetec PMR-171, with a companion app (Linux, and Windows to try). This is a test build for 2 m, 70 cm, APRS and GPS, made from what testers of test.17 and test.18 told us. [CHANGELOG.md](../../CHANGELOG.md) has everything since test.18. [The manual](../manual/README.md) explains the settings.

## What is new

- **You pick the power on 2 m and 70 cm, in steps.** They go from next to nothing to all the radio can send: fifteen in SSB and CW, four in FM. A step is always the same setting of the transmitter, whatever watts the radio reads. "V/UHF transmit" is now just off or on, and "full power" is the top step. Turning it on starts both bands at step 1, except a memory channel in use, which keeps its own power. <!-- TX -->
- **SSB and CW on 70 cm,** from the microphone and the key, and more power for them on 2 m. Test.18 held 2 m SSB and CW to about 2 W. <!-- TX -->
- **A watt limit for each band,** 25 W on 2 m and 14 W on 70 cm unless you set it lower. In FM the power now comes down a step when it goes over, and the radio keeps sending. SSB and CW still stop. In CW dots a limit acts only at about twice its watts, by our sums: hold the key down once first and look at the watts. <!-- TX -->
- **A meter scale for each band,** to make the radio's watts agree with your wattmeter. <!-- TX -->
- **The APRS beacon is set from the APRS page.** Press 2 there. The page shows the frequency the beacon goes out on, and says so when it isn't the APRS frequency of your region. If your call sign or grid isn't right, it says what is wrong with it. APRS has its own group in Settings. <!-- TX -->
- **GPS fills in your grid,** and it stays when the fix is lost.
- **GPS on the newer part, a cellular module,** should no longer come and go. The radio was losing characters from it. Nobody has tried this on a radio with that part yet.
- **The "Last V/UHF transmission" page** shows the mode, and asks for 3 seconds when the key-up was too short to read. <!-- TX -->

## Power on 2 m and 70 cm

Watts depend on your supply. All of these are at 12 V. FM, from @aramder's bench radio: <!-- TX -->

| Where | Step 1 | Step 2 | Step 3 | Step 4 | The stock firmware |
|---|---|---|---|---|---|
| 144 to 148 MHz | next to nothing | 3.3 to 3.7 W | 8.6 W | 10.4 W | 11 W |
| 430 to 435 MHz | 5.5 W | 5.8 W, not read | 6.2 W, not read | 6.6 W, not read | 6.6 W |
| 435 to 440 MHz | 4.8 W | 5.4 W, not read | 6 W, not read | 6.7 W, not read | not measured |
| 440 to 446 MHz | 3.5 W | 4.7 W | 5.8 W, not read | 6.8 W, not read | not measured |
| 446 to 450 MHz | 1.5 to 2.1 W | 2.9 to 3.9 W | 5 to 5.7 W | 6.5 to 6.9 W | 6.5 to 6.7 W <!-- TX --> |

"Not read" means worked out from the levels beside it. SSB and CW go from about 0.1 W to about 11 W on 2 m and 7 W on 70 cm at 12 V, worked out too: over 5 W on 2 m and 4 W on 70 cm nobody has measured the watts or the stray signals yet. [The manual](../manual/05-transmitting.md#power-steps-on-2-m-and-70-cm) has the steps. <!-- TX -->

**On 70 cm, SSB and CW also send a weak signal about 100 MHz below the dial, and it grows with the power.** With the dial from 430 to 435.3 MHz it falls between 330 and 335.4 MHz, which aircraft use for landing. We read about 19 mW there at 4 W (step 9, 12 V). At 7 W (step 15) we expect 70 mW or more by our sums; nobody has measured it. The stock firmware sent 22 mW with the dial at 446 MHz, so outside that band; nobody has read the stock from 430 to 435.3 MHz. Until our upper steps are measured, use a dummy load there or stay low: step 9 or lower at 12 V, step 7 at 13.8 V and step 5 on a full pack at 16.8 V (the last two are worked out). FM and SSB share one power setting, and FM's lowest step there is already about 5.5 W, so look at the step after you change from FM or recall a channel. <!-- TX -->

More volts give more watts. The stock firmware gave 15 W on 2 m and 8.2 to 8.4 W on 70 cm at 13.8 V, and we expect ours to come close to that at the top step. <!-- TX -->

- **Step 1 of FM on 2 m is so low that nobody will hear you.** Use step 2 or more, for APRS too. <!-- TX -->
- The watts the radio shows are our firmware's own estimate. On @aramder's radio at 12 V it was within 4 % of the analyzer from 3.7 to 5.3 W. On other radios, and at higher volts, nobody has checked it. <!-- TX -->
- **SWR protection isn't proven on these bands,** so the radio may not stop at a bad SWR. Use a matched antenna, checked with your own meter, or a dummy load. <!-- TX -->

## Read this before you update

- Back up your settings and channels in the app first.
- **Update the app too.** A computer program that sets the power through an older app counts in 25 steps. On 2 m and 70 cm the radio refuses a step it doesn't have, but a lower one can still be far more power than the program asked for. <!-- TX -->
- If "V/UHF transmit" was on already, it stays on: SSB and CW on 70 cm now transmit too, and your old power setting carries over. Look at the step before you key. <!-- TX -->
- From test.15, 16, 17 or 18, install it by cable or USB stick.
- From test.14 or older, read [the install notes](../install.md) first, and "Read this before you update" in [the test.17 notes](release-notes-test17.md).

Start at a low step, on a band your antenna matches. <!-- TX -->

## Tried on a radio

The [release page](https://github.com/picocryptfan/openpmr/releases/tag/v1.0-beta1-test.19) says what this exact file did on my radio, receive only. This build has not transmitted on 2 m or 70 cm yet, and the GPS change has not been tried on a radio with the newer part. <!-- TX -->

Test.18 was read on @aramder's bench: FM at the low level on 2 m and 70 cm, and one APRS beacon, which another receiver decoded at close range. The settings that made those are the same in this build. The rest is tested on a computer. <!-- TX -->

## Known not to work

As in [test.17](release-notes-test17.md#known-not-to-work). [Known issues](../known-issues.md) has more.

## What we need tested first

These five would help most:

1. **The power steps on 2 m and 70 cm, in FM:** 3 seconds or more at each step into a matched antenna or a load. Your meter's watts, the radio's, and your supply voltage. Does each step give more than the one before? <!-- TX -->
2. **SSB and CW on 2 m and 70 cm:** does somebody hear you, how far away, and at which step? <!-- TX -->
3. **APRS on your region's frequency** (144.800 MHz in Europe, 144.390 in North America), at step 2 or more: do you show up on a map? <!-- TX -->
4. **GPS**, five minutes outside: does it keep its fix, and is the grid right?
5. **Receive on 2 m and 70 cm:** a repeater or a handheld. Is it as good as the stock was?

A photo of ABOUT's "Last V/UHF transmission" page after a key-up tells us most of what we need. [Tests we need](../reports/tests-needed.md) has the longer list, for HF, the tuner, CW, digital modes and the app.

Before you send a photo, cover your call sign, your position and your serial number.

## Install or update

Have the stock `FW-NEW.bin` for the version your radio came with before you start: it is your way back, and it isn't here. The radio needs 11.0 V or more.

Check the download first: `sha256sum -c SHA256SUMS` in its folder.

By USB stick, from the stock firmware (V3.6.0 or later) or an OpenPMR build (from test.13 or older, install test.15 first):

1. Copy `FW-NEW.bin` to the top folder of a FAT32 stick of 8 GB or less.
2. Turn the radio off, put the stick in the USB-A port, and turn the radio on.
3. Wait for "Finished.", then pull the stick out, or the radio installs again at the next start.

From the stock firmware, turn the radio off and on once more before you use it. [The install notes](../install.md) have what to do if it fails.

By cable, from OpenPMR test.15 on: press "Update the radio" in the app, or run `pmr171 fw update FW-NEW.bin`.

## Going back

To test.18, 17, 16, 15 or 14, save a backup in the app first. Your settings, channels and keys stay (tested on a computer). Look at the power on 2 m and 70 cm before you key. In test.15 and test.14 a few transmit settings come back on their safe choice ([known issues](../known-issues.md), 33). Check TX lock and your settings afterwards. <!-- TX -->

To test.13 or older, read [the steps in the test.14 notes](release-notes-test14.md#if-you-go-back-to-an-older-build) first: a TX lock you set since is gone, and a key you cleared since is back. <!-- TX -->

To the stock firmware, install your stock file from a stick, or use the app over the cable with V3.7.2, V3.7.6 or V3.7.7. The cable way hasn't been tried on a radio yet. [The install notes](../install.md#going-back-to-stock) have both.

## Report a problem

Send a photo of the screen, what you did, the firmware name and your radio's version.

- GitHub: https://github.com/picocryptfan/openpmr
- SimpleX: https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50
- Facebook group: https://www.facebook.com/share/g/1AQC6XLp1Q/

## Thanks

- Aram ([@aramder](https://github.com/aramder)): the watts, the stray signals and the first decoded APRS packet on the bench, and code reviews.
- [@IU1WXY](https://github.com/IU1WXY): app fixes (#442) and stock firmware notes, the CW text command among them.
- Erwin ([@pe2six](https://github.com/pe2six)): the [PMR-171 Test Studio](https://github.com/pe2six/PMR171-Test-Studio), a virtual PMR-171 that runs our firmware file on a computer.
- The testers of test.17 and test.18 on 2 m, 70 cm, APRS and GPS. The beacon's new place, its frequency on the page, the GPS mend and the power steps all come from your photos and questions.

GPLv3 or later ([LICENSE](../../LICENSE)). The firmware's source is in this repository under `uhsdr/`.
