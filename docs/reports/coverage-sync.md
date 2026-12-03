# coverage-sync: coverage.md and next-jobs.md brought up to what is built (3 Dec 2026, 13:02 UTC)

Branch `coverage-sync` (from master ce98838). Docs only; the fork is unchanged. Commits: coverage.md, then next-jobs.md, then this report (see `git log`).

## coverage.md
- 10 of 77 rows changed, 67 already right (including SSTV, WeFax, FT4, JS8, KISS and the others the brief doubted: all were current).
- Changed: CW trainer (Koch sender glued), typed CW (keyer glue built), QRSS beacon (beacon built), WSPR (receive glue, screen, speed), SWR sweep, ATU (tuner glue, relay writes held off), encryption and hopping (glue built), FreeDATA and file transfer (datac, LDPC, ARQ on the host; in progress), USB audio (ids and the USB/SDR setting; in progress).
- Header counts now: built, untested on the radio 32 (was 25), in progress 7, planned 31 (was 38), not planned 7; done on the radio 0. No device report says any changed row ran; none is called working on the radio.
- Rows still planned, none with work done:
  - Needs nothing (host or glue first): spoken menus, FST4 and JT65 family, FT2, PSK31 (UHSDR's), Olivia family, NBEMS, FreeDV RADE, IL2P and FX.25, QSL services, DX cluster, spots (RBN, PSK Reporter, WSPRnet), activations, TCI server, on-screen keyboard, themes and languages, and the compatibility rows 88 to 91.
  - Receive only: CTCSS and DCS, rotator and amplifier keying, birdie calibration and RX recorder, external keyboard (needs a glue first).
  - TX: voice recorder and keyer, CW over the network, FreeDV 1600 and 700D (UHSDR's, screen job open).
  - The owner: DMR, D-STAR and the other digital voice rows (module photos, `dmr-trace`), Ethernet (PHY name), audio over Bluetooth (phone test), remote station over the internet (pairing design).

## next-jobs.md
Title date and time updated. Left lines changed for items 25, 36-38, 42-43, 59, 60 and 62, 61, 63, 66, 78 and 84. Item 61 and 63 and 66 were split out of the "not started" line (they are built or in progress). Length: +2 lines.
- Correction: item 84 said T9 had glue; the report and the fork's `drivers/pmr171/` show the module only, so it now says no glue.

## Disagreements left (cell not changed)
- Row 41 FreeDV 1600, 700D, 700E (UHSDR): table says planned; `freedv-screen` and `freedv-mockup` show the mode in the Modes list and a screen job, and I could not tell from the reports whether the screen is merged. Left.
- Row 81 audio over Bluetooth: `bt-fw` says our firmware runs the module and lets the phone go on MUSIC; I could not tell whether audio plays. Left as planned.
- Row 83 and next-jobs 42-43: `crypt-glue` and `hop-glue` say the ARM builds were not run (syntax check only); a later merge check may have run them. The cell says glue built, untested on the radio, and does not claim a build.
- Row 26 FT8 and others cite "ARM builds pass (merge check 28)" in sibling rows: not re-checked against that run.

## Checks
`make -s -C firmware check` ran at the end: "cores compile clean". It does not check doc links, so none were checked by it; every report link I added names an existing file in `docs/reports/` (listed with `ls`, not by a link checker).
