# release-notes-2: the public text for 1.0-beta1-test.9, brought up to today's merges and TX results

Agent: pmr171-dev, Sonnet (docs). Call budget 45, hard: 12 for reading, 25 for writing, 8 for checks and the report. Never guess (a hard rule since 8 Dec 2026): every claim comes from `CHANGELOG.md`, `git log`, the reports or `STATUS.md`; what isn't recorded isn't claimed. Written 9 Dec 2026 by the coordinator.

## Why
The owner, 9 Dec 2026: "Once you need eyes on an swr meter let me know. We will finish all our jobs. Review the code, flash it to my radio to test it works, release the firmware and I'll ask someone on Facebook to check the swr and power", "Dmr doesn't need to be finished for us to do the release", "Yeah don't wait for vhf/uhf", and "Let me know when the release is ready and send me the Facebook post to go with it." Your branch's first pass (`docs/reports/release-notes.md`) was written before today's later merges and before any RF; master is now merged into it (4576515f).

## Start
Worktree `/home/user/Work/pmr171-wt/release-notes`, branch `release-notes` (main only). Read `~/claude-guides/claude-style-guide/STYLE.md` whole first. Then by search and ranges: your branch's `CHANGELOG.md` test.9 section, `docs/public/release-notes-test9.md`, `README.md`, `docs/public/facebook-post.md`; `git log --oneline --merges 560f1bde..HEAD` for what landed; the reports of today's merges, first lines and results only: `txif-import`, `tx-selftest-9dec` (the key-ups, items 1-10), `tx-vu` (§ tx-vu-2 too), `chan-steps` (§ chan-steps-3 too), `chan-steps-review` (note 5), `legacy-startup`, `legacy-fonts`, `teardown-notes`, `dmr-proto`, `dmr-static-2`.

## What to write
1. **TX, replacing every `[TX: ...]` placeholder**, as the records say: RF on HF since the TX IF comes from the radio's own store; key-ups by the coordinator on 40 m only (FM and USB), so other HF bands are "not yet tried"; at full power on 40 m about 1.2-1.3 W by the radio's own meter, against about 21 W from the stock firmware on the owner's meter: a known bug, cause not found yet; the radio's own power and SWR readings not yet checked against an outside meter; refused in this build, each with the reason the radio shows: 2 m and 70 cm (57), FM from 17 MHz (58), from 60 MHz up (59); 6 m USB below 60 MHz not yet tried. VHF/UHF is the next build's work. The SWR trip, the watt limit and TX Lock hold as before; TX Lock is on in a fresh install of this test build: say where to turn it off (find the menu path in the user guide or the settings rows, with its source).
2. **What else changed since your first pass**: channel power in steps 1-25 (and how a channel saved by an older build reads), the start-up checks from our own tables, CAT mode setting (USB/LSB below 10 MHz, NFM; no mode change while keyed), each with "built and tested on a computer" unless a record says it was seen on the radio. DMR: only what's recorded (host-tested groundwork, nothing to use yet), or leave it out.
3. **Known bugs**, adding: the TX power above; the channel extension limit (`chan-steps-review` note 5, in plain words); anything else the reports list as open for these merges.
4. **Thanks**: the README's "## Thanks" line for Aram's teardown goes in the GitHub release text too, word for word.
5. **What to test**, in the release text and the post: testers with an outside power or SWR meter, starting at power step 1 and going up a step at a time only while the SWR stays low, report the band, frequency, mode, power step, the meter's forward watts and SWR, which meter, and what the radio's own meter showed; where to report (the three links). No step above what their antenna and meter are rated for.
6. **The Facebook post**, on top of `docs/public/facebook-post.md` in place of your first draft (keep the older posts below): about 120-180 words, what test 9 brings and fixes, the ask in item 5 in two or three lines, then the three links last, exactly: SimpleX https://smp9.simplex.im/c#Ixki4hzee9br677QHpBZWGd1RBneFeV3H1YMBsyfN50 , GitHub https://github.com/picocryptfan/openpmr , the Facebook group https://www.facebook.com/share/g/1AQC6XLp1Q/ .
Lines that depend on the coordinator's flash test of the final build carry `[radio: after the flash test]`; keep them few. The changelog's date stays "(date when published)".

Name: OpenPMR. Canadian spelling, plain words, no hype, no legal commentary, no personal details, no unit calibration values.

## Leave alone
Code, `STATUS.md`, `uhsdr/`, `vendor/`, `swd/`. No device, no builds. Nothing published: no tag, no release, no push to master. Scratch under `$CLAUDE_JOB_DIR/tmp/rn2-*`.

## Checks
Every repository path in the new text exists (`ls`); the three URLs are exact; `grep -n "\[TX:" ` finds none. Commit each item and push the branch. Report: add a `## release-notes-2` section to `docs/reports/release-notes.md`, at most 12 lines: the files, the placeholders left, anything the records didn't say. Hand back at most 4 lines.
