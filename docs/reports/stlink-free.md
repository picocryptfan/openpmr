# Working on the radio without the ST-Link: the last software (28 Dec 2026)

Merged on 29 Dec 2026 as #488, with master 0a6b5cc3a merged in. It holds #379 (PEEK) and #384 (SCREEN_GET) and replaces both. It was tried on a radio, receive only.

## What was done
- 5cef73211, fbcf20021: `dev-peek` and `screen-usb` merged onto master, 14 and 3 conflicts. Message ids 0xD3 to 0xD6 and bits 1 and 2 of the second capability word were still free. The refusal check is now layout check 9.
- 68f74534f: what a merge alone would have lost or left open.
  - The screen hold (#342) and the screen read met only in a test image before. Their two joint fixes are here: a draw dropped by the hold leaves a key page's rows marked, and a screen read is refused as busy during a hold.
  - The refused list, brought from 23 to 28 Dec: V/UHF's levels, factors and learned curves, the 10 m guard's factor, the power table's copy, the CAT calibration hold, the settings on their way to the store, the store's index and the RS-232 jack's bytes. 176 other names were looked at and listed as readable, with the reason.
  - `tools/devpeek-secrets.py` fails on a source file with a variable in RAM that its list doesn't know.
- f51595271: `tools/swd/usbshare.py`, `usb-bin/openocd`, `usbwhich.py`: the radio's port shared by one program and readers of the memory. Scripts written for the probe run unchanged, but for flash reads.

## After the review of 60462aaf0 (five points)
- **M1**, 78b786956. A PTT off waited up to 17.75 s for a program that had stopped reading. Now nothing toward the radio waits for a reader: 64 KB is kept for the program, then the oldest whole frames go, and the script says so. A reader of the memory that doesn't take its answers is dropped. Tests: the PTT off within 0.1 s with a program that reads, one that doesn't, and such a reader. The old script failed all three.
  - Nothing may be keyed through the share: its first lines say so. PTT on, sends, tunes, key presses, TX lock off and VOX on get ERROR 4; reads, receive settings and every stop pass. It hasn't been tried with a key-up on a real radio, so it isn't trusted with one.
- **M3**, 78b786956. When the radio is lost, or the script is told to stop, every process CMD started ends too: its process group, and those in groups of their own (as `timeout` and `setsid` make), found by this run's own socket name in their environment. SIGTERM, then SIGKILL after 10 s. The test has one of each, one that ignores SIGTERM, and an outsider that lives on. The old script failed it.
- **M4**, 78b786956. Not safe, so a port in CAT use isn't shared. What the firmware does when a link session opens on a port where CAT has keyed (`test_usbq`, on the glue's own code):
  - The HELLO leaves the CAT key-up on, and claims the port. The CAT's PTT off then goes to the link, which drops it.
  - Every CAT packet starts the session's 5 s again, so a program that polls never gets its CAT back.
  - The 5 s end gives the port back to the CAT, but unkeys no CAT key-up. The next PTT off does. By reading, DTR falling, the TX timer or a protection does too.
  - So the share passes no bytes that aren't link frames, but for a CAT PTT off, with a BYE first when a reader's session is open. The readers are refused until the program closes its port. The old test that CAT bytes pass unchanged is replaced, as that was the fault.
- **M5**, 019822b80. A development image calls itself `1.0-beta1-test.16-devpeek` at start-up, in About and to the app; `usbwhich.py` prints that name and says what it is. `tools/not-test-image.sh`, which `release-files.sh`, `tester-zip.sh` and `publish-firmware.sh` ask, refuses the mark in the image. `test-images-refused.sh` has both cases, by the mark and by the name; with the old scripts and header, 4 of its checks fail.
- **M2**, not in the repository: the comparison run's script on the maintainer's computer. Its step for refused places could not fail. It also asked for `txc_vul`, which the link-time optimizer renames in the ELF, so the radio would not have been asked for it. Now each word is asked for, only the count and address are kept, and every step can end the run (29 tests against a stand-in radio, each step made to fail in turn).
- 888a5b0df: the review's test of the two joint fixes, 49 checks.

- **On a radio, 28 Dec, receive only** (a87d2d811, put on over USB): the refused places were refused, `diag` and `ts` read alike by the probe and over USB. `usbshare.py run` with `run.py diag` stopped: `run.py` asks which chip it is before every row, and those three registers (CPUID, DBGMCU_IDC, FLASH_OPTSR_CUR) weren't on the radio's list. They are now, with a test that holds `run.py`'s guard against the list. The second run (0dd65fff5) stopped a step later: `run.py` also wanted the ST-Link's own greeting and voltage. Over the share it asks for neither now, and its first line says "over the shared USB cable"; the same `symbol` and `diag` lines are a test by both ways.
- **The whole comparison, 29 Dec 2026, 00:45 to 00:57 UTC, receive only** (the image of 0dd65fff5; no firmware file changed since): `diag`, `ts` (98 of 100 words stood still), `pmr171_nor` (1,024 of 1,024) and `pmr171_cpuload` (14 of 23) read the same by the probe, over USB and through `usbshare.py`; sectors 0, 14 and 15 have the same hashes; `txc_vul` and `pmr171_txcal` are refused, every word. The two pictures of the screen, 3 s over USB and 60 s by the probe, differ only in the clock, the S-meter, the spectrum and the waterfall.

## The next merges
The development build stops until each new variable has its line in `tools/devpeek-secrets.txt`. After merging master in:
- #480 (`fall-hd`): `open pmr171_oproto_glue.c iq the received I/Q on its way to the link: no key, no message`. By the review it also has 3 conflicts with this branch.
- #482 (`vu-last-mends`) and #484 (`vu-open`): `open pmr171_meters_glue.c early_ms when the drive went on, a time`. Both add the same variable: the first to merge adds the line, the second keeps it once.

## A release holds none of it
Without `PMR171_DEV_PEEK=1` the code isn't compiled. Layout check 9 fails any image not named `*-devpeek.elf` that holds PEEK's functions, list or mark, and the three release scripts refuse the mark.

## Tests
| Suite | Result, on 019822b80's files unless said |
|---|---|
| `test_usbshare`, `test_usbpeek`, `test_usbscreen` (pytest, no devices visible) | 100 passed |
| `test_scrjoint`, `test_devpeek`, `test_scrread`, `test_oproto` | 49, 2,565 and 280 checks, and `test_oproto`: 0 failed |
| `test_usbq` | 446 checks, 0 failed, on 78b786956's files |
| `test-images-refused.sh` | 78 passed, 0 failed |
| ARM compiler, syntax, development, release and receive-only flags | 0 errors in the 28 files changed since f51595271 |
| Firmware builds of f51595271 (the queue) | release, receive-only and development: rc 0, layout ok |

## Not checked
- The merge check on 9776edff4 passed: the full host suite, the tool tests, `cargo test` and the release and receive-only builds.
- The share has only met a stand-in radio. What its reads cost the radio beside a full audio stream is not known.
- A decoder that the share lets on can answer by itself where the radio is set to (JS8's automatic replies), and VOX can key: TX lock stays on while it runs.

## Defaults chosen
- V/UHF's own levels can't be read over USB, as they are this unit's calibration. Reading them still takes the probe.
- A program that closes its port closes the radio's port too, so an unkey on a closed port works as it does without the share.
- No dependency, permission or changelog change: a release doesn't change.

## Next
The queued builds' results, the merge check, then the receive-only comparison and the day without the probe.
