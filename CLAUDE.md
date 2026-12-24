# OpenPMR

The project's rules, for every maintainer and agent. How work reaches `master` is in `CONTRIBUTING.md`, which wins where `docs/working.md` disagrees.

Each maintainer's own rules; an agent follows only its own maintainer's file (`docs/maintainers/README.md` says which):

@docs/maintainers/picocryptfan.md
@docs/maintainers/aramder.md

Fail-safe: if an agent can't tell which maintainer it works for, or that maintainer's file didn't load, it acts as if every permission in the file were "no": in particular, it never keys TX.

This file rides on every call of every session and agent: keep it under about 600 words. Rules needed only for one kind of task go in a doc this file points to. `docs/working.md` has the repositories, worktrees, merges, builds and tests.

Read `docs/project-rules.md` before plans, briefs and feature ideas (the purpose), stock and tuner work, unknown hardware, and each new version (the README).

- TX lock is a setting, off by default, each user's own choice (@picocryptfan, 27 Nov 2026). The TX range is a setting with three choices, in @picocryptfan's words "regional, what's covered by the filters, and wide open" (30 Nov 2026): regional is the selected region's bands inside the filter bound, filters is what the filters and PA cover (the default), wide open skips that bound. Regional also covers the region's CB, marine, MURS, FRS/GMRS and like services (5 Dec 2026: "on based on ham region + cb,marine, murs, etc."). No channel is TX-locked by default; a per-channel TX off only as a setting the user picks in the channel programmer (5 Dec 2026). The SWR trip and every other protection hold in all three. Public text says nothing about TX outside the ham bands, and nothing but the user's own TX range and TX lock restricts it (9 Dec 2026: "Don't mention anything about tx outside ham bands and don't restrict it either"); and "We will not test tx out of ham bands" (9 Dec 2026).
- Sideband is the user's choice in every mode, digital modes too (@picocryptfan, 15 Dec 2026: "people need the ability to change the sideband if they choose to"). The default is the recommended sideband for each band and mode, set automatically (@picocryptfan, 21 Dec 2026: "Set the side band automatically for the default or recommended side band for each band and mode"); the 15 Dec "USB as default" was not about the sideband ("I don't remember referring to USB as default for all bands"). CW is its own mode, with no sideband choice (@picocryptfan, 16 Dec 2026: "Cw is its own mode. Its just a carrier").
- Other models: the firmware must stay flashable on the TBR-119 and Q900 later (@picocryptfan, 28 Nov 2026). Anything that differs by model goes in tables keyed by the model id and board variant, as the receive filters do, never hard-coded to the PMR-171.
- Name: OpenPMR (@picocryptfan, 4 Dec 2026: "We will call it OpenPMR"), on the boot screen and in public text.

## This project's own rules

- One repository, `picocryptfan/openpmr` (`master`), public since 6 Dec 2026 21:21 UTC (@picocryptfan: "Yes go ahead"); the UHSDR fork is folded in at `uhsdr/` (issue #2). Everything pushed is public: no personal details, keys or stock material. The fork is GPLv3: any binary given to anyone else comes with its source.
- Never commit anything under `vendor/` or `swd/`: stock firmware, manuals and SWD dumps are proprietary, and the dumps hold this unit's calibration. Docs describe the stock firmware in our own words, with no copied passages or images. Our firmware never erases or writes flash sectors 0, 14 or 15, or the serial EEPROM (it holds the unit's calibration). Builds: started only through `tools/build-uhsdr.sh`.
- Stock features such as encryption and frequency hopping are kept and improved. No legal commentary in docs, briefs or replies: using them is the operator's call (@picocryptfan, 27 Nov 2026).
- Docs: `docs/hardware-reference.md` (the hardware), `docs/stock-firmware.md` (what the stock firmware does), `development/hidden-settings.md` (every setting hidden or removed, and why; @picocryptfan, 8 Dec 2026), `docs/briefs/`, `docs/reports/`.
