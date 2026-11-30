# decoders-verify: NavTex and DSC tables checked against the ITU texts

Agent: pmr171-dev, Opus high (decoders whose output ships safety messages to a screen). Call budget 35, hard: about 12 to get and read the texts, 13 for fixes and tests, the last 10 for the checks and the report. Written 30 Nov 2026 10:39 UTC by the coordinator. Host only: `firmware/navtex`, `firmware/dsc`, `firmware/fsk` and their tests.

## Why

`decoders-host` (`docs/reports/decoders-host.md`) wrote some of its tables from memory: the NavTex (SITOR-B) 7-bit code table, which signal goes in the DX slots during phasing, the DSC phasing sequence and its error-check rules, and the position quadrant digits. Its encoder and decoder agree with each other, so its tests can't catch a table that is wrong on both sides. A wrong table would show garbage, or a wrong position, from a real station.

## Read

- `docs/reports/decoders-host.md`, `firmware/navtex/`, `firmware/dsc/`, their tests.
- The texts, fetched with `curl` into `~/Work/pmr171-wt/decoders-verify/build/specs/` (gitignored; never commit them): ITU-R M.476 or M.625 (the 7-bit code and phasing), M.540 (NAVTEX), M.493 (DSC: phasing, the format and expansion symbols, the error-check character, positions). The ITU publishes them free as PDFs; `pdftotext` reads them. If a text can't be had, say which and what you used instead (an open decoder's source as a second opinion, read only: nothing copied).

## What to change

Worktree `~/Work/pmr171-wt/decoders-verify`, branch `decoders-verify` here from local `master` (`65e1322` or later); the coordinator makes it and sets the commit identity.

1. Compare each table and rule above with the text. List every difference in the report with the clause it comes from.
2. Fix each difference in the code. Add tests with vectors built by hand from the text (a known NavTex header such as `ZCZC` with its B1-B4, a DSC distress call with a position in each quadrant, a bad check character refused), so a table wrong on both sides now fails.
3. Report `docs/reports/decoders-verify.md`, at most 40 lines: the differences, the fixes with commits, what only an off-air recording would confirm, Next.

## Leave alone

- No fork, no builds, no device. `ft8-fixes` and `ft8-web` run meanwhile in `firmware/ft8`, `firmware/oproto`, `pmr171/` and `web/`: keep out of them. No change to `firmware/Makefile` unless a new test file needs a line.
- Commit nothing from the texts: our own words and the values only.

## Checks

- `make -C firmware check test` and `make -C firmware decoders-table`, each under a timeout of 900 s or more (another job's build may hold the machine).
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin decoders-verify` the first time). Running record: write the report at your first commit and keep it current, pushed inside a command you run anyway.

## Done when

Branch `decoders-verify` is pushed with the checks passing. Hand back at most 8 lines.

## After

The coordinator merges; then `decoders-glue` (the fork's audio taps, main-loop poll, screen and link outputs, settings) once `ft8-fixes` is merged.
