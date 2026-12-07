# app-about: the ABOUT app

Agent: pmr171-dev, Opus high. Call budget 40, hard: 6 for reading, 20 for the app and its tests, 14 for the checks and the report. Written 7 Dec 2026 15:38 UTC by the coordinator.

Read `docs/briefs/app-series.md` first: its rules hold. Worktree `/home/user/Work/pmr171-wt/app-about`, branch `app-about` in both repositories (main 22f9adf8, fork 04e75e15: today's local merge).

The ABOUT tile (`uiapps.c`, "Version, serial number, licences", `UA_K_NOT_BUILT`) opens an ABOUT screen: OpenPMR and the release name (`PMR171_RELEASE_NAME`), the build's commits and date, the board found (`pmr171_board`, its name), the MCU's unique id as the serial number, the calibration's source and state (`pmr171_eepromcal_result`; the `tx-enable` job is changing that import now, so read it through one small function you add, which it can fill in), the source address `github.com/picocryptfan/openpmr`, and "GPL-3.0-or-later; based on UHSDR". Up and down scroll if it runs past the body. The app's link (`web/`) needs nothing new.
