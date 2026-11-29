# coverage-design: the small-screen plan, the radio and phone split, and the roadmap changes, against the owner's measure of done

Agent: pmr171-dev, Opus xhigh. Call budget 30, hard: about 6 for item 1, 7 for item 2, 6 for item 3, 4 for item 4, 3 for item 5, the last 4 for the report, the commits and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:03 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force.

## Why

The owner's measure of done (29 Nov 2026): "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software." The owner asked how our small screen can be used better and which apps the radio can run alone and which need the phone's or computer's hardware. `x6200-deep-dive` gathered the facts in `docs/coverage.md` (75 rows). Two gaps: its radio-alone calls rest on other microcontrollers, not our H743's budget, and its fourth pick leans on WSJT-X, JS8Call, fldigi, Pat and FreeDATA, which the measure rules out as the route to done (they stay as compatibility). This job is the design pass that turns the list into a plan the owner can agree to.

## Read only

- `docs/coverage.md`, `docs/reports/x6200-deep-dive.md` and `docs/reports/x6200-research.md` (all), `docs/roadmap.md` (the goals, the rules for the order, the release table, items 28 and 45-75), `docs/stock-firmware.md` (its section list, the keys and the stock's apps), `docs/hardware-reference.md` (search "Display", "USB", "Bluetooth", "LAN", "PG3", "encoder").
- `tools/panelsim/README.md` (what it renders today).
- Fork, branch `pmr171`, read only: `mchf-eclipse/linker/arm-gcc-link_h7_pmr171.ld` (the RAM banks and flash region), the size line in `build/merge-check.out` (the last merged build; don't build), and UHSDR's layout code (`ui_driver.c`'s layout tables, by name) for what the screen code already has. Whether our PMR-171 build includes FreeDV (search the build's defines).

## What to do

Worktree `~/Work/pmr171-wt/coverage-design`, branch `coverage-design` here (the coordinator makes it and sets the commit identity). Docs only.

1. The budget: our flash and RAM today per region, and what's free. For each radio-alone candidate (FT8 and FT4, FreeDV 1600 and 700D, the CW, RTTY and PSK decoders, SSTV, APRS and a KISS TNC, satellite Doppler, the SWR sweep plot, band plans and memories, a logbook), its flash and RAM from the deep dive's sources or the library's own figures, marked measured or estimated; which fit together in the image, which need RAM in turns, and what data could live on the PG3 SPI flash if the hardware reference gives its size and the stock's use of it.
2. The route to done for each row of `docs/coverage.md`, with no other software: the radio alone; the radio plus our web app in a browser (the link, per platform); the radio plus a native app of ours (the platform and why a browser can't); or closed. For each row the deep dive routed through another program, name our part that replaces it (on the radio, or in our app, for example an open library built for the browser), and keep the compatibility test as its own row. Edit `docs/coverage.md` in place: add an "our route" column and change "where it runs" where item 1's budget says otherwise.
3. `docs/screen-plan.md` (new): the views for 320x240 with no touch (main, decoder text, FT8, the app launcher, links and pairing, SWR sweep, sleep, and the stock's own apps), each with its pixel rows, what it shows and the keys and encoder it uses, named as the stock's keys are. What changes when a phone or laptop is linked (the radio's screen as a second display: for example the phone shows the waterfall and the radio a big frequency and meter). What UHSDR's layout code already gives, and which views panelsim can render now and what it needs for the rest.
4. The link plan, in short: one open protocol over USB serial, Bluetooth and the LAN (x6200-research's recommendation, or say why not); where the web app comes from (served by the radio over the LAN, a cached offline web app, the radio as a USB drive holding it); per platform what works. Browser support as of 29 Nov 2026 (caniuse, checked by the coordinator): Web Serial in Chrome and Edge 89 and later and Firefox 151 and later on desktop, Chrome on Android, none in Safari or on iOS. iOS is the LAN or a native app. Write the `file://` Web Serial test as exact steps for the owner (a short try in desktop Chrome, no radio needed).
5. Roadmap changes: an exact list by item number, new items with their place in the release table, following the roadmap's rules for the order. Say which of the deep dive's proposals you take and which you don't, and why. Don't edit `docs/roadmap.md`: the coordinator applies what the owner agrees to.

## Leave alone

No device, no code, no builds, no `firmware/` or fork changes. No web (this agent type has none): anything that needs a source goes in a "to check" list. Copy no text from other projects. Commit nothing from `vendor/` or `swd/`, no stock disassembly, no values from this unit. No legal commentary.

## Checks

- `make -s -C firmware check test 2>&1 | tail -3` passes (nothing in it should change).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin coverage-design` the first time).
- Running record: write `docs/reports/coverage-design.md` at your first commit and keep it current, in plain words, sentence case, Canadian spelling. Commit it with each docs commit, never in a call of its own.

## Done when

Each item is done or named as left. Report at `docs/reports/coverage-design.md` (at most 80 lines): the budget table, the counts by route, the ten to build first against the measure (not against other software) and why, the roadmap changes, the owner's questions (one per line, each with a recommendation and what happens if they say nothing), the "to check" list, Next. Hand back at most 12 lines.

## After

The coordinator merges `coverage-design`, asks the owner the questions, applies the roadmap changes they agree to, and writes briefs for the first of them.
