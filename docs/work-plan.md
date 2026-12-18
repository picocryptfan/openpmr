# Work plan from 16 Dec 2026

@picocryptfan, 16 Dec 2026: "yes to your roadmap. Add for 1.0 release to cleanup our github page. Make sure the manual, and windows and Linux apps are available to download beside the firmware." And: "Cw. Doesn't need a sideband. Cw is its own mode. Its just a carrier."

The 14 Dec plan is in `docs/status-archive.md`. The 1.0 list comes from `docs/reports/stable-plan.md` §2 and §3 and the answers to its questions. Each item names the pull request, report or brief that `stable-plan.md` gives for it; where none is named, none exists yet. Order is the order of work.

## Now: TX, the TX meter and the tuner
1. The tuner memory: `docs/reports/tuner-memory.md`.
2. The 20 W hold until a supply current can be read: `docs/reports/power-watts.md` (PR 37), question 9.
3. Channels and CAT in watts: `chan-power` and `pwr-watts` (queued, no brief yet), on the table from `pwr-table` (PR 37).
4. The TX merges, in STATUS's order: #48, #36, #30, #50, #53, #38, #34 (after `update-34`), #35 (after `update-35`), #27, #26, #41, #51, #25, #45, #61, #59. `flash-room-3` merges first: #48, #61 and #6 fail the bank 1 floor today.
5. The radio sittings, each key-up told first to the maintainer whose radio it is:
   1. The meter: rows 1-10 of the TX plan (PR 17).
   2. CW, SSB and the timer: rows 11-18 (PR 17; PR 23 `cw-drive-2`, PR 33 `cw-band`).
   3. The stock: rows 20-21.
   4. The tuner: rows 1-8 of the tuner plan (PR 16; row 4 needs its own OK).
   5. Power on each band: 20 W within 10 % of an outside meter (`power-watts.md` §5, items 5-7).
   6. The heat run, after `pa-record`.

## For 1.0, in order
1. A duty-cycle limit and temperature derating (`pa-derate`), after the heat run (`pa-safety.md` §2 and §4, jobs 7-8).
2. VHF and UHF TX: the trace (PR 29), row 21, then the job that sets the confirm (`PMR171_VU_CONFIRM`).
3. Receive faults:
   - PSK31, APRS and NAVTEX show nothing, and JS8 has never decoded a real signal.
   - The first start after an install can leave TX off (no job yet).
   - The sideband pick for RTTY and PSK (`sideband-free` part 3). CW is its own mode and has no sideband: it is only a carrier.
4. Flash room: the store move (PR 6, `store-v3-fix-3`), then `layout-11` with a stick install. Storage use is reviewed for efficiency too.
5. The apps:
   - Every setting reachable from the app (R-51 to R-56, A-4 to A-13).
   - The Windows build (no job yet).
   - The front panel per model, from the model table.
   - The app gaps list.
6. Old UHSDR code: only the parts behind a fault seen on the radio are rewritten before 1.0. The rest of the legacy purge waits (`docs/legacy-purge-plan.md`).
7. Docs:
   - The user's manual: every key, screen and setting, the TX range and lock, each protection and its message, updating and going back to stock.
   - README's lists, and `docs/coverage.md` brought up to date.
8. The GitHub page cleaned up. A job lists what the repository page holds (description, topics, README, releases, branches) and proposes the clean-up. Nothing is removed without the maintainers' yes.
9. Each release carries the manual, the Windows app and the Linux apps as downloads beside the firmware.
10. A candidate build passes the must-pass tests (test record, groups A to C) on its exact file. Then 1.0, when both maintainers agree.

## After 1.0 (1.x releases)
@picocryptfan, 16 Dec 2026: "let's not worry about higher power till after 1.0 let's figure the power out for what stock users expect first." And on the phone app first: "Yes if the phone app can be done easily we will." The rest's order is not set.
- The phone app and Bluetooth control, first if a study finds it can be done easily (`phone-app-study`, no brief yet).
- More power than the stock gives.
- DMR (`docs/dmr-design.md`, jobs 3-10).
- The planned coverage rows, one finished feature per release.
- Ethernet and remote over the internet.
- Hopping and encryption on air.
- The TBR-119 and Q900.
- Our own bootloader.
- Our own Hamlib driver.

## Each phase ends with
This rule of the 14 Dec plan still fits, so it stays: a test build compared with the last release on the radio, a look at the screen, README and the post updated, and a release only on the maintainers' word.
