# public-writeup-1: the GitHub README, a Facebook post, and tonight's test pass

Agent: pmr171-dev, Sonnet (docs). Call budget 30, hard: 10 for reading, 14 for writing, 6 for checks, commits and the report. Written 6 Dec 2026 20:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The repositories are going public soon. The owner wants a write-up for GitHub and for Facebook: what's built, what isn't, what's in the works, what comes first, and what needs testing. They also want a test pass they can run tonight, so that a definitive repair list is ready for Monday 8 Dec. The goal for that list: a build people can test and use, with TX on.

## Start

Worktree `/home/user/Work/pmr171-wt/public-writeup`, branch `public-writeup` (main 179e42c6). Before you write anything, read `~/claude-guides/claude-style-guide/STYLE.md` in full: it rules every word here (plain words, sentence case, Canadian spelling, no hype, no AI-sounding phrases, real specifics). Then read by grepping and reading ranges only, never whole long files:
- `docs/coverage.md`: the feature table and each row's status (built, host-tested, untested on the radio, planned);
- `CHANGELOG.md`: the test.1 to test.6 entries;
- `docs/tester-guide.md`: the headings and the install steps;
- `STATUS.md`: only "Pick up here" and "Waiting on me" (for the known faults below; never copy the owner's messages or anything personal);
- `docs/release-1-roadmap.md`: the headings and what release 1 needs.

## What to write

1. **`README.md` at the root** (at most 120 lines). OpenPMR: open firmware for the Guohetec PMR-171 (Q900 and TBR-119 hardware family later), based on UHSDR, with TX unlocked by default (TX range a setting: regional, what the filters cover (default), or wide open; protections hold in all three), and a desktop app (Linux now) to control and update the radio over the USB cable. Sections: what it is; status in one honest paragraph (early test builds, 1.0-beta1-test.6, tested on one radio); what works on the radio (only what was checked on the device); built but not yet checked on the radio; in the works; what comes first (the repair list below, then the first TX tests); how to try it (the tester guide, the backup first, the stock firmware can always be put back); what needs testing and how to report; licence (GPLv3 or later; the UHSDR fork `picocryptfan/pmr171-uhsdr` is GPLv3); the stock firmware and SWD dumps are never in these repositories. No legal commentary anywhere. No promises with dates.
2. **`docs/public/facebook-post.md`**: one post, at most 180 words, for ham radio groups, as a development update, not a release announcement: what it is, what works today, what doesn't yet, that testers are welcome later, and the GitHub link `https://github.com/picocryptfan/openpmr`. Plain and modest.
3. **`docs/test-pass-2026-12-06.md`** (at most 100 lines): a checklist the owner runs tonight on the radio and the app, each row with what to do, what should happen, and an empty result column. Group: receive (bands, modes, the S-meter against a known signal, the scope and waterfall), decoders on the air (FT8 on 7.074 MHz, JS8 on 7.078 MHz, RTTY, PSK31, CW), the screens (Apps grid, Settings, menus, every page drawn whole), the app (connect, control, the settings link, the firmware list, an update), and TX last: listed but marked "only with the coordinator, each key-up approved by the owner, into the antenna through the ATU, low power first". Then a section "Known repairs so far" with the list below, numbered, each with its source.

## Known repairs so far (6 Dec 2026)

1. The S-meter reads about 15 to 20 dB high: stuck at S9 or over, where the 2 Dec build read S6 on 40 m at night.
2. The app as its own program didn't reconnect to the radio's updater after the hand-off, so an update sat at "Waiting for the app" (finished from the command line).
3. The app's firmware list shows no GitHub releases without a token and doesn't say why (once the repository is public, no token should be needed).
4. Apps grid: on tiles 3 and 4 the big labels run into each other ("GPS" and "FHS" with a line through them); tiles 10 to 12 have no numbers; the help line is cut off ("DMR: Digital voice on DMR. The stock"); on the selected tile the small label is too faint to read.
5. Two Settings jobs not merged yet (two new build warnings in one; a failing check in the other).
6. The FM receive tone setting: "no tone" should mean off.
7. `tools/publish-firmware.sh` refuses a public repository; it must allow one once the repositories are public.
8. TX has never been keyed on this firmware: the first key-up comes with the owner present.
9. JS8 is built and host-tested but has never decoded a real signal on the radio.

## Leave alone

Code, firmware, `uhsdr/`, `web/`, `app/`, `tools/`, `STATUS.md`, `docs/status-archive.md`. No device, no `openocd`, no USB serial port. Nothing public: don't change any repository's visibility, publish a release or post anything. Scratch goes under `$CLAUDE_JOB_DIR/tmp/pw-*`, never `/tmp`.

## Checks

- every link in the three files points at a file that exists in the repository (a script, with the count);
- each file within its line or word limit;
- no personal details, no owner quotes, no legal commentary (a grep for "legal", "law", "licen" outside the licence section).

Commit each file alone and push the branch after each.

## Report

`docs/reports/public-writeup.md`, at most 15 lines: the three files, the checks with their results, anything in the sources that disagreed (for example a coverage row that says done where the changelog says untested), Next. Commit it alone, push. Hand back at most 4 lines.
