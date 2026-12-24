# Docs sweep: master's docs against the owner's corrections (21 Dec 2026)

Brief: docs-sweep (21 Dec 2026). Branch `docs-sweep` from master 1e030df4. Docs only: no code, no build, no radio.

## How

- Sources: `STATUS.md` § Decisions in force (master's and the coordinator's newer copy), the coordinator's job log, `CLAUDE.md`'s project rules.
- Checked: `README.md`, `CHANGELOG.md`, `docs/` (not `docs/briefs/`, not `docs/status-archive.md`), `docs/manual/`, `docs/public/`, `development/`, the help texts in `firmware/settings/settings.c`, by grep for each correction's terms.
- Open pull requests read for their files (`gh pr list --state open`, 21 Dec 2026): a hit one of them fixes is left and named.
- Defaults chosen: reports in `docs/reports/` are dated records and stay as written. Release sections of `CHANGELOG.md`, `README.md`'s "New in test.N" lines and `docs/public/release-notes-*` are history and stay. A change only an open pull request makes in the code is not written into docs that describe master's build: those lines are listed for when it merges.

## Fixed (commit 9a74ee0b)

| Correction (source) | Hits fixed |
|---|---|
| SOTA spots left out (the owner, 3 Dec 2026; STATUS Decisions, `docs/deferred-features.md`) | `docs/coverage.md:68`, `docs/roadmap.md:104` (item 86), `docs/next-jobs.md:34` (also: POTA and WWFF are built, per coverage), `docs/app-design.md:47`, `docs/deferred-features.md:44` (its "not settled" note) |
| The project has the close-up photo sets; never ask for photos it has (the owner, 21 Dec 2026; `docs/reports/board-photos-mic.md`, `board-photos-cam.md`) | `docs/next-jobs.md:7` (MSi001, WM8731-family codec, LAN8720 read on another unit; "close-up photos" no longer left), `docs/next-jobs.md:29` (PHY LAN8720; owner photos no longer asked) |

## Checked, left (with why)

| Correction (source) | Result |
|---|---|
| HF PA: an RD06HHF1 driving a push-pull RD15HVF1 pair (16 Dec photos; the owner, 21 Dec 2026) | `docs/hardware-reference.md`, `docs/hardware-unknowns.md`, `docs/tx-power-plan.md:30`, `docs/roadmap.md`: #218 fixes them |
| The stock firmware does auto tune: short TUNE arms it above the set SWR, long TUNE tunes now (the owner, 21 Dec 2026) | `docs/stock-firmware.md:51`: #228 fixes it. No other living doc says the stock has no auto tune |
| A short TUNE press switches the tuner on and arms auto tune at the set SWR, default 2.0; the tuner stays off by default (the owner, 21 Dec 2026) | Not built (tune-arms-auto, on #168). `docs/manual/04-settings.md:156` ("Auto tune at SWR (off by default)") matches master's code and #135; to change when tune-arms-auto lands. Manual tuner text: #223 |
| A held `.` no longer keys TX (the owner, 21 Dec 2026) | Master's code still keys it (`firmware/uikeys/uikeys.c:33`); #213 changes the code and `docs/keys-plan.md`. Stale once #213 merges: `README.md:71`, `docs/tester-guide.md:39` |
| MENU: a press opens the Apps grid, a hold the key directory (the owner, 21 Dec 2026) | #209 changes the code, `docs/keys-plan.md`, manual 03 and 04. Stale once #209 merges: `docs/tester-guide.md:116`, `docs/screen-plan.md:8`, `docs/settings-app.md:152-153` |
| The SWR trip, tuning, TX timer and PA temperature limit belong in the PA key's menu (the owner, 21 Dec 2026) | #209 (Power panel protections and tuner) |
| Front panel PTT key (the owner, 21 Dec 2026) | #213 |
| PA heat guard: show why the power dropped (the owner, 21 Dec 2026) | #211 |
| USB key-up ends when the PC program closes the port (the owner, 21 Dec 2026) | #216; no living doc says otherwise |
| Steps 26-30, the number red above 25 (the owner, 21 Dec 2026) | #214 (code and its report). "1-25" in `docs/manual/05-transmitting.md`, `docs/manual/03-keys-and-screens.md:54`, `README.md` describes master's build; to change when #214 merges |
| SWR trip speed stays as it is (the owner, 21 Dec 2026) | No doc proposes a change |
| FT8 tile restore stays as built (the owner, 21 Dec 2026) | No doc lists it as a fix |
| A mode switch to CW moves the dial to 7.030 MHz: a bug (the owner, 21 Dec 2026) | Only `docs/device-runs.md` names 7.030; no doc says the mode switch keeps the frequency |
| Sideband the user's choice in every mode, USB the default; CW its own mode (`CLAUDE.md`, 15 and 16 Dec 2026) | `docs/manual/07-modes-and-apps.md:5-7`, `docs/manual/04-settings.md:127` match. Question for the coordinator: `docs/manual/04-settings.md:123`, "LSB/USB auto" defaults to on (LSB below 10 MHz on SSB); whether the USB default covers SSB too is not settled in the sources, so not changed. `CHANGELOG.md:62` ("RTTY, PSK and CW come next") is in the test.11 section: history |
| TX lock off by default; on in a tester build (`CLAUDE.md`, 27 Nov; 4 Dec 2026) | Code: `pmr171_release.h:8` (1 in a tester build, else 0). Docs that say a fresh tester install has TX lock on match |
| TX range: three choices, filters the default (`CLAUDE.md`, 30 Nov 2026) | No contrary hit |
| Power as the step, not watts, until measured; no H/L range on the PA panel (9 and 10 Dec 2026) | `development/hidden-settings.md:54` lists the hidden H/L rows; no contrary hit |
| Watt limit 21 W HF, 6 W VHF/UHF, can be turned off (8 Dec 2026) | Superseded by later decisions: one watt protection, always on, its limit set by the user (the owner, mid-Dec, `docs/status-archive.md:741`), and the HF default 25 W (#119, the owner's OK of 17 Dec 2026). `settings.c:170` and the manual match them: nothing to change |
| PA bias settable by the user (8 Dec 2026) | Not built; `development/hidden-settings.md:9` still holds it, as the decision says until the job lands |
| Name OpenPMR; model-specific parts in tables keyed by model (`CLAUDE.md`) | No contrary hit in `README.md` or `docs/manual/01-before-you-start.md` |
| Public text says nothing about TX outside the ham bands (`CLAUDE.md`, 9 Dec 2026) | No hit: `CHANGELOG.md:203` names channel sets, not TX |
| USB stick flashing held until app flashing works (3 Dec 2026) | Overtaken: stick install and back is on the owner's 1.0 test list (21 Dec 2026); docs left |
| FM broadcast chip: `docs/next-jobs.md:26` asks for an owner photo | The photo reports don't name the FM chip, so the ask stands; left |

## Docs made out of date

None by this branch. `docs/reports/stable-plan.md:54,75` (question 4, 2 weeks) is a record and now answered; left.

## Next

Done. The date and the clean week were dropped at the merge into `next-image` (the owner, 22 Dec 2026); the lines named for #209, #213, #214 and tune-arms-auto change when those merge.
