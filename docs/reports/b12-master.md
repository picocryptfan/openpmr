# b12-master: test.15 joined into the next version (25 Dec 2026)

Branch `batch-12d`, from `batch-12c` 8e7682f23. One merge commit, dafc4c37f, brings in `master` f555ba4ac (test.15 as published). No radio, USB port or probe was used.

**Result:** the firmware code of the join is `batch-12c`'s to the byte, apart from the version name, which is master's (`1.0-beta1-test.15`). `batch-12c` already held test.15's two tuner mends as commits of its own (0c32759a0 for 6a76c81d9, 58d9f8639 for 7ce3f38b7), so neither is lost and neither is applied twice.

## Transmit hunks

Master changed seven files under `firmware/` and `uhsdr/`. `pmr171_tuner_glue.c` and the power floor's glue are not among them: they are `batch-12c`'s.

| File, hunks | test.15 | batch-12c | Kept |
|---|---|---|---|
| `tuner.c`, 1: range 0's steps | 80 m from step 9 (2.4 W) to 11 (5.3 W) | the same lines | the same, once |
| `tuner.c`, 2: the end for low power | only while no reading has been good yet (`!(step_known && got_reading)`), and its comment | the same lines; beside them the TX timer's 60 s for a tune, the watts notes, and the FM text | both |
| `tuner.h`, 1: `TUN_LOW_DWELLS` | 3 to 10 | the same | the same, once |
| `test_tuner.c`, 11 | 80 m's step and watts, ten low readings, forward power that moves with the load | the same lines; beside them the tune's end by the TX timer | both |
| `test_tuneoff.c`, 1 | 80 m "Up to 5 W" | the same; beside it stand-ins for the window guard | both |
| `test_tuner_glue.c`, 4 | 80 m at step 11, ten key-ups before "low power" | the same; beside them the held power and the watts notes | both |
| `test_pwrfloor_glue.c`, 1: the one conflict | a sweep's step is the lower of the floor's and the tune's | the same, and the drive held to that lower step; the tune's watts by CW's drive, the sweep's apart from it | `batch-12c`'s: it holds test.15's check and is stricter |
| `pmr171_release.h`, 1 | the name test.15 | test.14 | master's |

Every line master added in these files is in the join, but for one in `test_pwrfloor_glue.c`, which the stricter one replaces.

## Texts

- **Changelog:** test.15's section is as published. "Not released yet" above it has 37 lines, none of them also in test.15's section. Four lines both sides had changed: AM and the compressor are cut to what is new since test.15. Two more were test.15's own mends in other words and went.
- **"Going back to the stock firmware"** stood under test.14 in `batch-12c`. Neither test.14 nor test.15 has it (`--erase-openpmr` is in neither tree), so it moved to "Not released yet". The install notes, manual 02 and known issue 24 now say "after test.15". The correction in test.14's own section (whether the stock firmware writes in sectors 12-13 isn't known) stays.
- **Known issues:** 38 to 42 keep test.15's numbers. Plain DIGI is 43. 41 and 42 say what the next version mends. Test.15's README and manual 09 said 40 items where its list had 42; both now say 43.
- **"Low power", FreeDV, AM in watts, the 47 Hz scope shift:** `batch-12c` said "up to test.14" for things test.15 still has. They now say test.15 (also in `protocol.md` and `rigctld.md`).
- **Left out:** test.15's line in manual 05 that the lowest step on 80 m is too low for an SWR. The next version has no such lowest step, and it says "Under 5.0 W: no auto tune" when the power is set.
- **Not changed:** comments in `txprotect.h`, `web/settings.js` and two web tests that say "to test.14" for the shorter TX timer; test.15 has the shorter one too.

## Checks, on dafc4c37f

- `test_tuner` 428,500 checks, `test_tuneoff` 1,222, `test_tuner_glue` 12,703, `test_pwrfloor_glue` 1,729,700, `test_settings` 6,447,595, `test_tune_glue`: 0 failed in each.
- `armsyn.sh` plain, dev and rx: 0 errors, each over the 5 C files that take in the one header changed since f28c803d9 (`digi-tx`, whose two images the queue built). Not the whole firmware again: the version name is the only code change since then.
- Web tests: 909 passed, 0 failed. Page load: pass. Release name test: 27 passed.
- Links in the changelog, README, manual and public notes: none broken.
- Not run: the full host suite (the merge check's), the browser layout check of the web app.

## Next

The queue builds both images of this branch's head and runs the layout check in the build: `fwrx batch-12d`. Its result is in `builds-run.out`. Then the review and the pull request, by the coordinator.
