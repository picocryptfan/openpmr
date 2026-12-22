# tuner-bit: the tuner setting in the 0x0B reply (21 Dec 2026)

Brief: `tuner-bit` (coordinator's brief folder). Branch `tuner-bit` from `origin/master` 81c55f29.

## The stock's d21 (0x0B reply byte 27), from the radio's own image
Traced in the SWD backup (linked at 0x08020000), builder 0x08052fb8, d21 stored at 0x0805312a:
- bit 0: the byte at state+0x45A, OR'd in unmasked; every writer found stores the constant 1.
- bit 1: constant 2 when state+0x59D is non-zero.
- bit 2: the byte at state+0x59E shifted left 2, unmasked; no writer found by its offset: its range is not known.
- bit 3: the byte at state+0x59F shifted left 3, unmasked; its writers store the results of 0x0805f920 (0 or 2), 0x08065128 (0 or 1) and 0x0805fd18 (range not fully traced). So a 2 there sets bit 4, not bit 3 (a stock quirk, not copied).
- bit 4: constant 16 when state+0x143 is 1; bit 5: constant 32 unless state+0x128 is 1.
- No constant sets bit 6 or 7. They can be set only if state+0x59E reaches 16 or state+0x59F reaches 8; no path traced does, but 0x59E's writer and 0x0805fd18's full range are not known.
- Clients: the stock app decodes bits 0-5 each as (b>>k)&1 (pmr171-re docs/12, the d21 row), so it ignores 6-7. Guohetec's Hamlib backend does not decode the flags byte (pmr171-re docs/17). Our own `cat_status_decode` read bits 0-5 only.

## Chosen bit
d21 bit 6 = the tuner setting on (`pmr171_tuner_on`, what a short TUNE press toggles), and 0 in an image with no tuner (`Pmr171Tuner_Present`). Bit 6 rather than 7: both are clear in every stock path traced, and bit 7 stays free for a later flag. No other byte of the 24 is unused by the stock.
On V/UHF the bit still shows the setting: `tun_key` toggles it on any band, `tun_band` finds no band there and nothing is recalled; it takes effect back on HF.

## What the Hamlib driver should do
- Read d21 bit 6 as the tuner's on state before a TUNE press, and press only when it differs from what the user asked for.
- Telling our firmware from the stock by this bit alone is not possible: a stock radio reads 0, the same as our tuner off. Our firmware answers the open protocol's version and capabilities request (`docs/protocol.md` §2) and the stock does not (not checked on a stock radio here: not known); a driver that wants certainty asks that first, and trusts bit 6 only on our firmware.

## Changes
- (code commit) `cat_status_t.tuner_on`, encode/decode of d21 bit 6, `glue_fill_status` fills it; test `t_status_tuner_bit` in `firmware/test/test_cat.c`.
- (docs commit) `docs/test-plan-usb.md`, the Tune row's read-back names d21 bit 6. The byte layout lives in `firmware/cat/cat_status.h`; no other doc lists the 0x0B bytes.

The code commit is 5beb125c (`git show --stat` lists the four files).

## Tests
Not run: a merge check (`tools/merge-check.sh`) was still running at the job's last call budget, and the brief holds builds while one runs. Before the code, `t_status_tuner_bit` cannot build (no `tuner_on` field); after it, the result is not known until run.
The glue tests (`test_catfreq_glue`, `test_catptt_glue`) extract single functions and do not compile `glue_fill_status`; the firmware build covers that line.

## Next
The coordinator: `cd firmware && make build/test_cat && ./build/test_cat` on 5beb125c or later, then the firmware build through `tools/build-uhsdr.sh`.

## Identify (hamlib-drv-4, 21 Dec 2026)

A host can't tell our bit 6 from a stock radio's 0 by the bit alone, so CAT `0xF0` (ours only, read only)
now replies "OPMR" and a layout version (1: d21 bit 6 is the tuner). The stock echoes it or sends nothing
(`docs/hardware-reference.md`, CAT protocol). Code `c3592d4f`, test `t_identify` in `firmware/test/test_cat.c`
(committed first in `94da6635`, where it failed 4 checks; passes with the handler). The Hamlib driver asks once at
open (`docs/reports/hamlib-upstream.md` on `hamlib-drv`).

## Build and radio results (22 Dec 2026, head 006756a2)

- Build and host test (the coordinator's runner): firmware build ok, `test_cat` passes. This replaces "Not run" under Tests above.
- Radio, receive only, nothing keyed (run folder `20261222T001244Z-rx9`, local; installs verified: sectors 1-9 read back, sectors 0 and 15 match, sector 14 as in rx-5, diag problems none):
  - R10 6/6 level reads and power-step sets, step restored.
  - R11 4/4: `U TUNER` presses and the 0x0B d21 bit 6 read 1, 1, 0, 1 with the probe. The bit follows each press and ends as found. CAT 0xF0 identify answered.
  - R12 94/94 CAT gap commands, restored. R13 16/16 band selects, frequency and mode restored.
