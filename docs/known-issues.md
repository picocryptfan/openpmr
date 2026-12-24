# Known issues for the 1.0 candidate

This is the list for the 1.0 candidate, the build after 1.0-beta1-test.11. It comes from test reports and from reading the code, not from a fresh run on a radio, so read an item that says "not confirmed" as a suspicion. "Fix" names the pull request that fixes the item. A pull request counts only once it is in the build you install: the release notes of each build say which ones are. Where a line says "no fix yet", nobody is working on it.

If you meet something that isn't here, [Report a problem](../README.md#report-a-problem) says what to send.

## Transmit and power

1. The radio's own power reading comes from a curve fitted on one radio, where it reads within -5 to +6 % of an outside meter from 1 W up on nine bands (CHANGELOG, `docs/reports/meter-fit.md`). It isn't checked on a second radio yet. Check it against an outside meter: turn on Low power (Settings › Transmit) if your build has it, so steps 5 and 10 are used as set, then key 3 s each at steps 5, 10, 15 and 25 and send the pairs. Fix: #66 (power in watts from the per-unit table).
2. Steps 1 to 6 give little or no power on 40, 20 and 17 m, and the power flattens above about step 20. Choose steps by an outside meter. Fix: #214 (steps 1 to 30), #313 (the drive follows the step on board variants A 0 and 1), #66.
3. Steps 26 to 30 (with #214): a channel saved at one of them comes back at that step, but in FM on every board, and in every mode on every board but A 2, the radio transmits at step 25's power. The main view shows it as "PA H 25 (28)" (step in effect, then the step you set). The channel programmer still shows the stored step, "step 28", with no mark. Keep channels at step 25 or below, or read the main view. Fix: #319 makes the channel programmer show "step 25 (28)" too, if it merges.
4. FM on 10 m from 28 MHz can put out far more than the step asks: two readings of step 1 gave 14.7 W (a second test radio, 28.500 MHz, 20 Dec 2026, 12.0 V; release notes of test.12) and 21 W (16 Dec 2026; `docs/reports/power-steps-16dec.md`). The new cap lowers it only in part. Check the antenna and supply before a first key-up there. Fix: #318 (FM on 10 m follows the step), if it merges; it hasn't been tried on a radio (issue #15). Because the radio can also send stray signals there, TX on 10 m and 6 m is refused, in any mode, unless you turn on Settings › Transmit › 10 m and 6 m TX, which is meant for a dummy load or tests.
5. The SWR reading is wrong both ways: none where an outside meter read 1.9, and 1.3 to 2.6 into a 50 ohm load. Trust an outside SWR meter. Fix: #163, #166, #169.
6. SSB is distorted at low steps (third-order products 6 to 13 dB below each tone at step 10). SSB with voice hasn't been measured at full power, and which sideband goes out hasn't been checked on a receiver. No fix yet.
7. At full drive on a 13.8 V or higher supply the watt limit can trip in normal use (25.0 W at step 25 on 12 m). On 17 m at step 21 a 33 W spike showed that the radio's meter could not see. Lower the step. No fix yet.
8. Derating and the duty budget use placeholder figures until a PA heat run sets them, so they can cut the power or refuse a key-up sooner than needed. Fix: #299 (the figures are set after the heat run).
9. There is no supply-current stop. Whether test.10's change to the PA9 line fixed the idle current on one radio is not known. No fix yet.
10. 2 m and 70 cm transmit is refused until its power has been read on a bench. No fix yet.

## Tuner and keyed changes

11. The radio's own tuner is off by default, and no relay has moved on a radio yet. Use an external tuner or a band your antenna already matches. Fix: #233, #208, #168 (tuner); #27, #74 (tune in CW).
12. A tune (TUNE held) trips only over an SWR of 10, however often you repeat it: time spent at an SWR of 3 to 10 doesn't add up to a trip. The tune's own time limit and the duty budget still end it. Don't repeat TUNE into a bad load. No fix yet.
13. A mode change by FT-817 CAT while keyed skips the AM power cap, and a knob turn in channel mode while keyed leaves a half-applied channel and can raise the power. Don't change mode or channel while keyed. Fix: #311, #260, #277.
14. After a refused key-up the tuner asks again on each tick for up to 1 s (code read, not confirmed). The SWR sweep already stops at its first refusal. Fix: #233 (a refused tune key-up ends the tune), if it merges.

## Channels, settings and the link

15. FM and AM channels don't apply their mode on recall, so a channel can come up in the wrong mode. A channel's filter can differ by how you entered it; the cause is not known. Fix: #98, #108 (a receive-only radio check of the fix passed on 22 Dec 2026).
16. A stale power step can come back after an older build saved the channel: no byte tells that build's write apart, so this is a known gap (`firmware/chanui/chanui.c`, the comment above `ext_read`). No fix yet.
17. Fixed in test.10, after it showed on test.9: the first start after installing over the stock firmware could fail to set up the settings store, so transmit said "TX off: no calibration loaded" and nothing was kept. An install started by power-on and one by USB stick over the stock haven't been tried since. If you see it, turn the radio off and on again and tell me.
18. A knob turn from the app failed once. Control can end during a key press sent from the app. Two link losses (about 72 s and 184 s into a run) were seen once and not again. The cause is not known. No fix yet.
19. Hamlib's own PMR-171 driver (model 40001) reads no S-meter, power or SWR. Use the app's rigctld server with Hamlib model 2 instead. Fix: #220, #250; #217 (a patch to Hamlib's driver, a draft).

## Receive, modes and the apps

20. The S-meter isn't checked against a known signal, noise reduction hasn't been listened to, and some frequencies show birdies. Within 12 kHz of a filter edge the filter follows the radio's oscillator, not the signal. No fix yet.
21. FT8 and FT4 decode real signals on the radio. JS8 never has there (its slot fix is tested on a computer only). PSK31, APRS and NAVTEX showed no decode, and sending digital modes is untried. Fix: #302, #305 (JS8, PSK31).
22. Switching to CW can move the dial to 7.030 MHz. One path is found: closing the FT8 tile puts the dial back to where it was before the tile. Not changed; noted on #213.
23. The Settings app has drawing faults on some screens, the USB audio panel drives nothing, the Freq. calibration row shows but does nothing, and the calibration trims are read only. Fix: #188 hides the row; the rest has no fix yet.
24. The apps are Linux first (Chromium, Chrome and Edge; Firefox, Safari and phones are untried). "Go back to the stock firmware" in the app refuses every file for now, and the app can't talk to a radio on the stock firmware, so the first install is by USB stick. Fix: #82 (Windows build), #290 (the stock restore).
25. The About screen's Board row shows the model and the board variant, A 0 to A 3, not the board's marking, so it won't match what is printed on your board. The V4.0 you may have seen is the stock firmware's About screen. Whether your radio has a GPS or compass module is not known; without one the GPS app says "No GPS data". No fix yet.
26. After a crash or a long stay on the rescue screen, the receiver may hear nothing: the noise is low on every band and no station comes through. Restarting or updating doesn't bring it back. Hold POWER for 3 s to switch the radio off, then turn it on again. This was seen twice on one radio, on 30 November and 23 December 2026, and on 23 December the POWER button cured it. The cause is not proven. The likeliest is the receive chip's control lines, which nothing drove while the rescue screen was up. This build holds them still from the first step of our firmware, in the rescue and during an update too. The stock bootloader runs before that, and nothing of ours holds them then. Whether that ends the fault is not known yet, so tell us if it happens to you.
