# app-gps: the GPS app (DIR in the stock)

Agent: pmr171-dev, Opus high. Call budget 45, hard: 6 for reading, 24 for the app and its tests, 15 for the checks and the report. Written 7 Dec 2026 15:58 UTC by the coordinator.

Read `docs/briefs/app-series.md` first: its rules hold. Worktree `/home/user/Work/pmr171-wt/app-gps`, branch `app-gps` in both repositories, stacked on `app-about` (main b5f41e9a, fork 059a8d8b). That ABOUT build was still running when this started (its first try failed on a Makefile comment, fixed in fork 059a8d8b): if your build fails in the ABOUT files, fix it in a commit of its own and say so.

The GPS tile (`uiapps.c`, `UA_K_NOT_BUILT`) opens a GPS screen, per `docs/screen-plan.md` §8 (DIR): grid locator (6 characters), latitude and longitude, speed, heading, height, fix state and satellites, UTC and the time source, sunrise and sunset for today at this position, and a compass rose (about 120 px) with the heading. Reuse `firmware/gps/` (`gps_now`, `gps_grid`) and `pmr171_gps_glue.c`; sun times are new, a small host-tested function in `firmware/gps/` (check against two or three known places and dates, within a minute).

Whether a GPS module and the motion sensor are fitted on this radio isn't known (`docs/hardware-reference.md` line 69: soft I2C 0x68, AK8963-class magnetometer at 0x0C). The screen must say "No GPS data" when no NMEA has arrived in 5 s, and the compass rose shows the GPS course when moving, or "No compass" when nothing answers. Don't add a sensor driver in this job: if none exists, say in the report what one would need. Panelsim scenes: with a fix, and with no GPS.
