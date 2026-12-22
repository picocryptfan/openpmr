# store-id-check: the PMR-171 store ids kept apart and in range

Branch `store-id-check`, off master 9dbee000e. Brief: `store-id-check` (22 Dec 2026). #107 (`meter-curve`) and #198 both took store id 988; #107's one commit not in #198, da871e06, was a build-time range check. This brings it over and adds a clash check.

## Done
- 57bacf7f6: three parts.
  - `ui_configuration.h`: da871e06's `#if`/`#error` check, rewritten for master's ids: METER_SCALE, APP_USE_7, TUNER_SEARCH, PA_TEMP_LIMIT and TUNER_MEM below `EEPROM_FIRST_UNUSED`, and METER_SCALE outside the tuner memory's 24 SWR ids. Left out from da871e06: PWRTAB + 84 (already in `ui_configuration.c`), TUNER_SWR + 24 (already a `_Static_assert` in `pmr171_tuner_glue.c`).
  - `tools/check-store-ids.py`: reads every `#define EEPROM_PMR171_* N` line. A setting's span is its own id, or the ranges its comment gives from that id on ("880-963"; "525-530 ... 531-532" joined). It fails on two spans that overlap, a span that reaches `EEPROM_FIRST_UNUSED`, or an id below 432 (the UHSDR ids). On master: 135 ids, 0 problems.
  - `firmware/test/test_store_ids.sh`, `make run-storeids` (part of `make test`): the real header must pass. Three broken copies must fail: APP_USE_7 set to 988 (same id), TUNER_SEARCH set to 900 (inside the power table), `EEPROM_FIRST_UNUSED` set to 994 (SB_KEEP 992-994 past the end). If a copy comes out unchanged (an id moved), the test fails too.
- No preprocessor check can find two equal ids without listing them all, so the clash check is a host test.

## Shown to work (on 57bacf7f6)
- `make run-storeids`: real header 0 problems; same-id, in-range and past-end each caught; "all passed".
- `#error` check: the header, its `#include` removed, run through `gcc -E -DPMR171_BOARD`. Real header passes. METER_SCALE at 995 stops on "a PMR-171 store id at or above EEPROM_FIRST_UNUSED"; at 970 on "inside the tuner memory's 24 SWR ids". These were scratch copies in the job folder; the tree is unchanged.
- `test_settings`: 6433455 checks, 0 failed.

## Chain heads (base 3155ab50)
I merged each head onto 3155ab50 with `git merge-tree --write-tree`, alone and on the chain so far, and ran the checker on the merged header. Order: batch 2 (163 166 169 168 117 215 288 232 266 94 129 194 82 126 127 128 112 264 251 73 116), batch 3 (273 274 275 276 278 279 280 282 285 292 272 286 250 284 290 291 78), then 260 277 208 214 66. Heads read before 12:51 UTC, 22 Dec; #214 was at 6b2521f6.
- None breaks the check, alone or on the chain. No step of the chain had a merge conflict.
- Only #66 (145b00eb) adds an id: EEPROM_PMR171_PWR_W 989, in the free gap 989-990 (136 ids, 0 problems).
- This branch merged with the whole chain's end merges cleanly. Checker: 0 problems. `#error` check: passes.

## Not done here
- Firmware build: queued through the coordinator's build queue (`fw store-id-check test_settings`) after this report's commit; its result is not known at hand-back.
- Full host suite: left to the merge-check queue.

## Docs
- No doc names the store ids' rules. A new setting's id now needs a comment range ("N-M") when it takes more than one id, or the clash check can't see its span.
