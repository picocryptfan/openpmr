# stable-plan: what 1.0 stable should mean, and what must be finished for it (16 Dec 2026)

Brief `docs/briefs/stable-plan.md`. Branch `stable-plan` from master 70c529dc. Read: the sources the brief names, README, `docs/roadmap.md`'s release table, `docs/test-record.md`'s headings, `gh` lists. Docs only: no build, radio or SWD. A proposal until the owner says yes. States below: **radio** (seen on the radio, where recorded), **merged** (built and host-tested, never run on the radio), **PR n** (done in a draft PR), **job** (running, STATUS 16 Dec), **queued** (in STATUS Next, not started), **not known**.

## 1. What 1.0 stable should mean
A release for any PMR-171 owner, not only testers, who installs from the Releases page by USB stick with no SWD probe. They can rely on: going back to stock by the same stick, with their calibration and stock settings untouched; receive on every band and mode the stock covers; TX in SSB, CW, AM, FM and the digital modes on every band their TX range allows, at the watts they set, within 10 % of an outside meter (power-watts' check); every protection (SWR, watts, PA temperature, supply, TX timer) seen to act on the radio; the tuner doing what the stock's does; full control from the laptop apps over USB; settings and channels kept through power-off; a manual. The rest of `docs/coverage.md` comes in 1.x, one finished feature per release. The docs disagree today: `docs/roadmap.md` calls 1.0 "a release others can use" (item 70), `docs/release-1-roadmap.md` says "1.0 stays the whole of `docs/coverage.md`" (question 1).

## 2. Must be finished for 1.0
### TX and its protections
- TX on HF: radio, on every band the filters allow (tx-plan §1; mode and step not recorded). FM, 40 m, step 25: 23-25 W on the owner's meter (STATUS, 15 Dec). SSB, AM, DIGI and the other bands: not measured. SSB's sideband on air: not checked on a receiver (README known bugs).
- CW gives 10 W where FM gives 23-25 W: cause open; reports PR 23 (cw-drive-2) and PR 33 (cw-band); rows 11-16 owed (tx-plan §2).
- 80 m held to about 20 W: job `cap-80m`. 10 m FM (issue #15, unconfirmed): job `fm-10m`, PR 36.
- SWR trip: merged, never seen tripping. Row 19 needs a known mismatch without a dummy load, the owner's call (tx-plan §2).
- Watt protection, one always-on limit the user sets: designed, PR 37 (the owner's yes to Q1-Q7 and Q10); `watt-protect` queued. Today's watt limit acts on the low meter reading (README known bugs).
- PA temperature limit setting: job `pa-temp-limit`, defaults from PR 39 (thermal-review). The 71 °C trip: merged, never seen (tx-plan §1).
- Supply trip: merged, never seen. Supply-current stop: `supply-guard` queued; no current can be read (power-watts Q8 no; Q9's 4.0 A estimate stands in).
- TX timer: merged, never seen (row 18). Duty-cycle limit and temperature derating: none; `pa-derate` needs the heat run (pa-safety §2, §4 jobs 7-8; question 5).
- Each refusal shown without keying (high temperature, supply, unknown model): `protect-forced` queued (tx-plan §3 F).
- VHF and UHF TX: refused by design (`PMR171_VU_CONFIRM 0`); PR 29 (vu-trace); row 21, then a job sets the confirm (question 3). 6 m keys by the HF path, never keyed on the radio (STATUS Queue).
- Dots after a key-up: fixed in tx-dots, not run (STATUS). Link state while keyed: PR 25, host tests waiting on the build lock.
- TX range's three choices, TX lock, region, the model question: merged (README); seen on the radio: not known.
- Channel power at any step 1-25: `chan-power` queued; a stale channel power step is a known bug (README).
### The power meter and power in watts
- Forward scale (setting 876): merged in test.11, not set; rows 1 and 5-9 set it (tx-plan §2). Which readers take scaled watts: PR 30. The stock's meter law: PR 21.
- Reflected and SWR shown: about 1.0 shown where 1.9 was real (tx-plan §1); open.
- One power setting in watts on every band: designed (PR 37); job `pwr-table`, then `pwr-watts` and `pa-record` queued; then the per-band step sitting and 20 W on each band within 10 % (power-watts §5 items 5-7).
### The tuner
- Against the stock: 20 behaviours compared; rows 3, 5-9, 11 and 16-18 differ, row 2 by the owner's choice, rows 14 and 19 not known (tuner-plan §1, PR 16).
- Done in PRs: 22 (stock read), 26 (relay test image), 27 (tune carrier in CW), 32 (sim check), 35 (app panel), 38 (the stock's search as the default; its job still running), 41 (tune strobe). Queued: `tune-ui`, `link-tune`, `tuner-auto` (waits on the auto tune SWR answer, Waiting on me). `tuner-hidden` held (STATUS); its PR #31 is closed.
- On the radio: relays never tried, long TUNE held off (README known bugs); tuner-plan §2 rows 1-8 owed.
### Receive and the modes
- Radio: receive and audio on 80, 40 and 20 m; every mode set and read back by CAT and by the link (README What works).
- `docs/coverage.md`, counted today: of 75 rows with a state, 0 done on the radio, 31 merged, 7 in progress, 30 planned, 7 not planned. Its summary is dated 3 Dec and lags README.
- Work-plan phases 0-1 (the baseline against test.10, the start-up band path, every way into frequency, band and mode): step states not read here. Receive rows owed: the list in STATUS Pick up here (bandpath-fix, sideband-free, ft8-text, ft2-radio, mode-row-push, screen-diffs, vhf-ui, merge 32, dimming).
- S-meter against a known signal and the noise tools by ear: not checked (README known bugs). PSK31, APRS and NAVTEX showed no decode; JS8 has never decoded a real signal (README).
- Sideband the user's choice in every mode: `sideband-free` part 3 (RTTY, PSK, CW) in STATUS Then; a digital mode's sideband is lost at power-off (README known bugs).
- The first start after an install can fail to set up the settings store, leaving TX off (README known bugs): a job for it: not known.
### The apps and the link
- Radio: the Linux desktop app connects, controls and updates the radio (README What works). A Windows build: not known (the owner's go-ahead, 8 Dec). Web app: test.10's load error fixed in test.11; test.11's web app on the radio: not known.
- Control ending during a link press; keypad entry and RIT/XIT by the link not tried (STATUS Known, open).
- Every setting from the app and the "world class" work: work-plan phase 5.1 (R-51 to R-56, A-4 to A-13), after phases 1-4. CAT: Hamlib's PMR-171 driver passed over USB-C, reading no levels (STATUS Queue).
### Updating and recovery
- Radio: install by stick and back to stock V3.7.2 by stick, checked byte for byte, 7 Dec; cable update from the app and `pmr171 fw update`, 6-7 Dec (README What works).
- Test record Group A (each way twice; sectors 0, 14 and 15 and the EEPROM read unchanged over SWD): results not read here; run again on the candidate's file (release checklist §4).
- Flash room: no free sector with settings in 10-11 and channels in 12-13 (STATUS Queue). The store move (PR 6, store-v3-fix-3) owes its radio run, then `layout-11` with a stick install (work-plan phase 4). Needed before the image grows.
- An unknown board runs receive only; the TBR-119 and Q900 keep their place in the model tables: merged (README); tested on those models after 1.0.
### Docs and the manual
- A user's manual: none (`docs/` has `tester-guide.md` and the `install.md` draft). It needs every key, screen and setting, the TX range and lock, each protection and its message, updating and going back to stock.
- README's lists and the post with each build (project rules); `docs/coverage.md` brought up to date.
- Release tools, checklist § Gaps C-E: the daily routine not yet run for real, the source archive's private path list for the owner to confirm, the toolchain pinned to this machine's packages.
### Testing
- Radio rows owed: tx-plan §2 rows 1-21, tuner-plan §2 rows 1-8, the receive rows above, power-watts' per-band rows, the heat run (pa-safety §3 B), then the must-pass set (test-record Groups A-C) on the candidate's exact file.
- Testers beyond the owner: one tester's report (issue #15) and the co-maintainer's PMR-171; how many run test.11: not known. Phase F proposes 5 to 10 owners on the candidate (release-1-roadmap § Phases).
- How long without a new fault: 2 weeks with no bug that bricks, loses settings or keys TX wrongly, proposed in release-1-roadmap § After release, not yet answered (question 4).

## 3. Can wait until after 1.0
- The phone app and Bluetooth control: the module's link is not yet measured (roadmap 45) and needs an Android device to test (roadmap 0.6) (question 2).
- Ethernet and remote over the internet: the Ethernet PHY is not yet identified (roadmap item 2).
- Hopping and encryption on air: parked by the owner until after a stable release (STATUS Parked, 8 Dec); TX hops stay refused.
- DMR jobs 3-10: they need the module sitting (work-plan 5.4). Our own Hamlib driver: held by the owner (STATUS Queue).
- The 30 planned coverage rows (FreeDV, Olivia, FreeDATA, logging, clusters, TCI and more): each is a finished feature, so a 1.x release of its own.
- A stock radio backed up from the app: the stock's settings in sector 14 stay untouched either way (STATUS Queue). Our own bootloader: not scheduled.
- More power, or a PA limit above 70 °C: needs the heat run (thermal-review §4, pa-safety §3 B); the PA parts are known from the photos we have (pa-safety §4 job 6). A measured supply current: no ammeter now (power-watts Q8).
- Tests on a TBR-119 or Q900: no unit to test on. The JS8 word list past 10,800 words: needs the flash room first (work-plan 4.4).
- CI on every PR (issue #9): its author marks it low priority; merge checks run locally. The rest of the legacy purge: question 6.

## 4. Order of work and the radio sittings
Jobs, in order: the 16 draft PRs waiting on the owner's yes (STATUS); the six running; STATUS Next (watt-protect, pwr-watts, pa-record, supply-guard, link-tune, tune-ui, tuner-auto, meter-scale, chan-power, protect-forced); the settings store's first start, the decoders that show nothing, sideband-free part 3, the flash room; the V/UHF confirm; pa-derate after the heat run; the manual and the doc updates; the candidate (release checklist §1-6). That is 10 queued in STATUS Next and 9 more named here with no running job (STATUS Running), plus work-plan phase 1 steps whose state was not read.
Sittings with the owner at the radio, each key-up told to the owner first: (1) the meter, tx-plan rows 1-10; (2) CW, SSB and the timer, rows 11-18; (3) the stock, rows 20-21; (4) the tuner, tuner-plan rows 1-8 (row 4 needs its own OK); (5) power in watts, per band; (6) the heat run, after `pa-record`; (7) the receive rows and the screen look, with the store move and a stick install; (8) V/UHF TX, and row 19 once a mismatch is chosen; (9) the candidate's must-pass set. Nine at least; a fix found in one adds a runner call, not a sitting. Then the tester round.

## 5. Questions for the owner (yes is the recommendation)
1. Should 1.0 stable mean §1's core, with the rest of `docs/coverage.md` in 1.x releases? If nothing is said: this stays a proposal, and `docs/roadmap.md` and `docs/release-1-roadmap.md` stay as they are.
2. Should the phone app and Bluetooth control come after 1.0, with the web app and the Linux and Windows desktop apps in it? If nothing is said: the phone stays at roadmap 0.6, before 1.0.
3. Should VHF and UHF TX be in 1.0 (vu-trace, row 21, then the confirm job)? If nothing is said: it stays on the must list.
4. Should 1.0 wait for a candidate run by 5 to 10 testers for 2 weeks with no bug that bricks, loses settings or keys TX wrongly? If nothing is said: the gate stays a proposal, and no 1.0 is tagged without your word anyway.
5. Should a duty-cycle limit and temperature derating (`pa-derate`, after the heat run) be in 1.0, since FT8 keys about 12.6 s in every other 15 s slot (pa-safety §2)? If nothing is said: it stays on the must list.
6. Should only the kept UHSDR parts that cause a fault seen on the radio be rewritten before 1.0, and the rest of work-plan phase 2 after it? If nothing is said: phase 2 stays as `docs/work-plan.md` has it.

## Job
Commits: 381f85f6 (brief), d9bef682 (report), fc3bd299 (master merged in: 16 commits, no conflicts); draft PR #49. Docs found out of date: `docs/install.md` says "Not yet tried on a radio" (README: both ways on 7 Dec); `docs/coverage.md`'s summary (3 Dec); `docs/release-1-roadmap.md` § Where we stand (3 Dec); the two 1.0 definitions above. Next: the coordinator reads §5 to the owner; on question 1's yes, `docs/roadmap.md` and `docs/release-1-roadmap.md` take this list.
