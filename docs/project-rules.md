# Project rules some tasks need

Rules of the project that only some tasks need, moved word for word from `CLAUDE.md` so it stays under 600 words (issue #3). `CLAUDE.md` says when to read this file; it and `CONTRIBUTING.md` hold the rest of the rules.

## Purpose: every plan, brief and feature idea

- What it's for, in @picocryptfan's words: "Build fully open-source firmware for this radio (Guohetec PMR-171 / Q900 hardware family), based on UHSDR, that runs 100% of the hardware and ships with TX unlocked by default — no region lock, no out-of-band restriction, no model lock." (`OPEN-FIRMWARE-HANDOFF.md`, 27 Nov 2026), and, of the stock firmware, "we will emulate the functionality, and make heavy improvements." (27 Nov 2026). Done, in their words: "This project will be 100% successful when all the ham radio protocols, features, and needs are fulfilled by this radio and a phone or laptop, without the need of any other software" (29 Nov 2026; the list is `docs/coverage.md`). Control, in their words: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application" (29 Nov 2026), and of the app: "I want our app to be world class, to compete with $1000's of dollar professional software" (9 Dec 2026). Every plan, brief and feature idea is checked against these.

## The stock firmware and unknown hardware

- "Stock" means Guohetec's firmware, never UHSDR's (@picocryptfan, 8 Dec 2026). The stock may itself be broken (8 Dec 2026: "We also have to assume stock can potentially be broken. It's not known to be well built."): what we take from it is checked against measurement and guarded by our own protections. The tuner copies the stock in every behaviour and setting: "We do what stock did. For all tuner preferences and settings."
- Unknown hardware is investigated (@picocryptfan, 8 Dec 2026: "If there is hardware or interactions we don't know anything about it must be investigated"): every chip, pin, bus or interaction not yet known goes on `docs/hardware-unknowns.md` with how it will be found out, and gets its job.

## Each new version on GitHub

- Every new version on GitHub, test builds too: update `README.md`'s what works, what doesn't and what isn't tested, its known bugs, and `docs/public/facebook-post.md`, in the same turn (@picocryptfan, 6 Dec 2026; `docs/release-checklist.md` 8.0).
