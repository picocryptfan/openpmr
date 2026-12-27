# vu-bench-9: the bench image that proves 2 m's power rule and its other modes

Bench only, on Aram's radio, never a release (`docs/reports/vu-bench.md`). No firmware was built, no radio and no probe were used. Tests on 9f04390da.

## What is in
- **6c2a25031**, the merge of `vu-2m-next` (f2ce595fe) into `vu-superhet` (e26f29ef7): 37 files with conflicts. The release's side was taken for the tools, the lists, the meter and the drive rule; the bench image's own lines were put back into the glue. The knobs are in the same commit, since the merged glue doesn't compile without them.
- **53ca3f350, fd5580c92, b7fabcd37, 9f04390da**: tests, and the image's room in the DTCM (512 to 1,792 bytes; the linker script and `keepram.h`).
- The sheet: `vu-bench-rows.md`, "Rows 27 to 29 again, and N3 to N10". Its commit and sha256 are blank until the image is built. Addresses move: they come from that ELF.

| Knob (`pmr171_vub_more`) | Rows |
|---|---|
| `run` 1, the rule drives | N5 to N10 |
| `run` 2, 2 m for 3 s | N3, N5 to N10 |
| `run` 4, power steps 1 to 25 | N5, N7, N10 |
| `run` 8, USB sound, a packet, USB, AM, CW, RTTY, PSK31, on 146.520 exactly | N6 to N10 |
| `run` 16, the curve left as it is, USB alone | N7 |
| `iq2`, the factor's second number from 1 s | N3 |
| `pmr171_vub_rec`, both counts each 10 ms, 300 pairs | N3, N5 |

Both words are off at every start and taken once at the key-up. A half-written word, or one that doesn't fit the others, refuses with 42. Nothing but 0 is taken on 70 cm.

## What stops a key-up, in every mode
1. SysTick, at 3 s (1 s without `run` 2): PA pins low, both DACs 0. The rule then raises nothing, and with the rule every later sample is 0.
2. The watt limit at 6 W. **It takes every result whole from the first one on**, where a release allows for the detector's high start. So a high first reading may end a good key-up early.
3. The SWR trip and the supply, as they were. Reflected is still not measured on either band.
4. The drive rule's own stop at 6 W: no drive to the key-up's end.
5. The image's most over the rule's factor: 378, 4.94 W at 146.520, the highest read, lowered by what the I/Q balance adds.
6. With the rule, the last thing on the samples: none over what 378 gives in FM, plus 5 %. It comes after the balance and the curve.

A tune, 5 kHz, LSB, SAM, FreeDV, the computer's own I and Q, and FT8, JS8 or pictures stay refused.

## With every knob off
- The tests bd6690523 had run through the merged glue: the two tables of 0x36, the DACs, the cut, the 30 s, the refusals.
- Test lines changed because the release's side changed: 10 m FM keys by the IF now (0xFFB8, was 0xFF90), so the chip's own FM is tested on 6 m; a mismatch of 3.0 on 2 m reads up to 3.4, as forward goes by the table; reflected under 72 counts is a mean of eight results; without the bench flag 2 m is refused with 76, not 57.
- Two things do differ from bd6690523: the watts shown on 2 m go by the table, and a watt limit the user sets under 6 W compares with those, so it acts later than before. The 6 W stop is at the same count.
- The check of the unit's DAC values had been taken out on the release side. It is back in `firmware/vubench`, with the table `vu-superhet` already had. No new value.

## A release build still refuses
- `test_vubench_off`: 329 frequencies on 2 m's and 70 cm's paths refused, nothing written. `test_unknown_board`, as shipped: 27,300 presses there refused.
- 15 shared files compiled with a release's flags here and at f2ce595fe: 13 give the same machine code and none holds a bench symbol. `pmr171_txcarrier_glue.c` differs in the number of one label the compiler makes up. `meters.c` differs by the key-up record's words 46 to 51, which `vu-superhet` has without the flag.
- `tools/test-vubench-refused.sh` 21 passed, on its made-up image; `test-release-files.sh` 19; `test-make-update.py` 32; the page's two test files 65.

## Tests
- 25 host programs, 0 failed, `test_vubench` with 1,069,176 checks among them. ARM syntax: 71 files, 0 errors, with the bench flags and with a release's.
- 19 broken copies of the stops: 17 caught by a failing check. Two (a run word let through on 70 cm; the rule without its bit) ended the test program with code 255 and no failing check read, so they are not counted as caught.
- A first copy of "the rule after the cut" was not caught; the test was mended (b7fabcd37) and catches it.

## Not checked
- The link, the image's size and `tools/check-pmr171-layout.sh` on it: they need the build.
- The last limit's call in `tx_processor.c` is compiled and read, not run in a test; the limit itself is tested.
- The full host suite and the app's Rust tests. `app/src/stick.rs` and its tests were taken from the release's side as they are.
- How long the rule's fit takes on the radio, and whether RTTY and PSK31 key from the panel on 2 m as they do on HF.

## Rows that can't run
N4: no measured load of about 3:1. N5 to N10 at another gain than 7, if rows 27 and 28 pick one: the rule has gain 7's numbers only.

## Next
Queue the build with `VUB_WT=vu-bench-9`, then the TX review of that commit, then fill in the sheet's commit and sha256. The reviewer first: `txc_vub_other` and `Pmr171VuBench_ModeOk` (what the modes open), `vub_run_set`, and the order of `Pmr171TxSwitch_KeyOps` (the words, the limit, then `guard_keyed`).
