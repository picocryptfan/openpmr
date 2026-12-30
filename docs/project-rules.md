# Project rules some tasks need

Rules of the project that only some tasks need, moved word for word from `CLAUDE.md` so it stays under 600 words (issue #3). `CLAUDE.md` says when to read this file; it and `CONTRIBUTING.md` hold the rest of the rules.

## Purpose: every plan, brief and feature idea

- What it's for, in @picocryptfan's words: "Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware family), based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default — no region lock, no out-of-band restriction, no model lock." (`OPEN-FIRMWARE-HANDOFF.md`, 27 Nov 2026), and, of the stock firmware, "we will emulate the functionality, and make heavy improvements." (27 Nov 2026). Done, in their words: "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software" (29 Nov 2026; the list is `docs/coverage.md`). Control, in their words: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application" (29 Nov 2026), and of the app: "I want our app to be world class, to compete with $1000's of dollar professional software" (9 Dec 2026). Every plan, brief and feature idea is checked against these.
- Firmware only: no plan, fix or advice asks for a change to the radio's hardware, such as an added filter (@picocryptfan, 27 Dec 2026: "we can attempt to improve it through software but we are a firmware project. We aren't going to modify radios"). A fault the stock has on the same parts is improved in software as far as it goes, and judged beside the stock on the same radio.
- Modes: every digital mode and decoder on the air is covered in time (@picocryptfan, 27 Dec 2026: "Eventually we will cover them all"). The radio itself has the most used ones, marine and air included, "without taking too much space for our features"; the companion app is the complete set, for receive and send. FreeDV and RADE are in the companion app only. The list is `docs/reports/modes-study.md`.
- The user's manual (`docs/manual/`) replaces Guohetec's (@picocryptfan, 27 Dec 2026: "Our manual will ultimately replace the manufacturers . so treat it that way"). A reader is never sent to theirs. Where theirs is unclear or wrong, ours gives the clear answer, or says what isn't known yet; its text and pictures are never copied.

## The stock firmware and unknown hardware

- "Stock" means Guohetec's firmware, never UHSDR's (@picocryptfan, 8 Dec 2026). The stock may itself be broken (8 Dec 2026: "We also have to assume stock can potentially be broken. It's not known to be well built."): what we take from it is checked against measurement and guarded by our own protections. The tuner copies the stock in every behaviour and setting: "We do what stock did. For all tuner preferences and settings."
- Meeting the stock is the bar for a release, not the end of the work (@picocryptfan, 28 Dec 2026: "just because it meets stock for release doesn't mean its not a priority to fix the emissions problem or any problem if possible"): what is still wrong then, stray signals first, stays a priority, mended in software where that can be done.
- What the stock does comes before extras (@picocryptfan, 30 Dec 2026). Where the stock does something badly, ours does it better, whatever the size of the change ("no, just do it better").
- Unknown hardware is investigated (@picocryptfan, 8 Dec 2026: "If there is hardware or interactions we don't know anything about it must be investigated"): every chip, pin, bus or interaction not yet known goes on `docs/hardware-unknowns.md` with how it will be found out, and gets its job.
- Linux first (@picocryptfan, 29 Dec 2026: "we are Linux first. So don't hold up Linux because of windows stuff"): what is ready and tested on Linux goes out for Linux. What is missing or untried on Windows is named, and follows.

## Each new version on GitHub

- Every new version on GitHub, test builds too: update `README.md`'s what works, what doesn't and what isn't tested, its known bugs, and `docs/public/facebook-post.md`, in the same turn (@picocryptfan, 6 Dec 2026; `docs/release-checklist.md` 8.0).
