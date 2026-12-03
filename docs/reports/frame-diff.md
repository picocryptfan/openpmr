# frame-diff: the end frames against the base, and the band rule

Job `docs/briefs/frame-diff.md`, 3 Dec 2026. Base rx-deaf (main f65c0bc9+report, fork 4f130707) against set-hang (main 503c82e8, fork ad5b497a). No code changed; no device calls.

- **Match**: both runs 41/41 scenes pass; end frames 36 of 41 identical (my diff of the PNGs; `compare.py` only compares against the mockup). The base run overlapped a second base run of the same code for about 4 minutes in the same `build/` (my mistake; the second was stopped by its timeout).
- `apps` 4238 px, x 21-303 y 42-198: Q-CHAT and MESSAGE gone, later tiles move up (set-hang 1fef94f3/ad5b497a). Fine, by design.
- `linked` 1186 px, x 88-313 y 95-105: the volume bar and its number, 24 in the base, 8 now: `SPKVOL_FRESH` 8 (panel-speed a8b5f839). Fine. Not the tick.
- `startup`, `startfail` 403 px, x 110-171 y 59-68: the build's fork commit printed on the screen, 4f130707 against ad5b497a. Fine (changes with every fork commit).
- `boot` 45 px, x 184-212 y 83-90: the build time on the boot test's screen (16:35 against 15:44). Fine (changes with every build).
- No draw is wrong: no missing text, shifted box, colour change or leftover in any of the five.
- **Band rule** (6e661087): too loose. A one-off run of `check.py`'s `Panel` on hand-made records (print 'A', then a full-width band over its rows): a band that erases A, one that sends other pixels there, and one where 'B' is printed into A's box but the band sends A's old pixels all pass the covered-text check; a narrow window over half of A still fails. Box checks don't catch them in the band scenes: `apps.man` and `set.man` hold 3 lines each (areas, no text boxes), and `text`/`blend` boxes accept any glyphs in the right colours. Cause: pixels sent by a band have no print as owner (`cur` -1), and a print over a whole earlier box counts as its redraw from the record alone, before any pixel arrives (that part predates bands, but only bands make it reachable).
- **Not fixed** (budget): the tightening needs the sim's help, so it was left for a fresh job.

## Next
1. Tighten: in `tools/panelsim/main/sim_main.c`, at `REC_TEXT_END` while a band is open, record the print's box pixels as drawn into the band (a new record, e.g. 0x63); in `check.py`, at the band's window end, each such print's box must hold exactly those pixels, else fail "band sent other pixels for text ..."; a print made outside a band keeps today's rule. Test it with the four cases above (`band.py` shape: records built by hand, fed to `Panel`), then panelsim on every scene and the brief's checks (no firmware change, so `make check` and the builds only if the fork changes).
2. Add `blend` boxes for each apps tile and SET row to their manifests, so erased text fails there too.
