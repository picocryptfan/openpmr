# Report: txprotect-stall (17 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/txprotect-stall.md`. Branch `txprotect-stall` from `txprotect-trips` e898f3af (#86). No radio used, no key-ups.

## The image and the records
- The radio ran the txrows-followup image (TXL2). Its build log ends 15:57:59Z, 18 s before txrows-followup's commit 2debd7e4 (15:58:17Z), which changes only `tools/swd/` Python files. So the image's firmware is the tree of c822fb54 (or of 2debd7e4, the same firmware), unless uncommitted firmware edits were in the worktree then: not known.
- Where the brief and the records disagree: the key-ups were not made by `tools/swd/run.py tx-row`. They were made by two scripts in the coordinator's scratchpad, `steptable.py` (one line per step in `steptable.log`) and `link.py` (link HELLO, CONTROL, PTT repeats). No row files exist for 16:59 or 17:34Z.

## Case 1: 17 m step 17, NO_SWR after 25 ms keyed (17:34:55Z)
- `steptable.log`: "keyed 25 ms ... flags 0xc00", key-up record read 8 s after the request.
- From the code: the image's SWR watchdog (`txpr_tick`) is the same as #86's base (7fec6f55): `git diff 7fec6f55 c822fb54 -- firmware/txprotect/txprotect.c` changes only the PA temperature rules. On that code, the first keyed tick adds its whole `dt` to `swr_wait_ms`, so a gap of 225 ms or more before drive-on plus 25 ms keyed reaches the 250 ms `TXPR_SWR_STALL_MS`. That is the case #86 fixed (`pre_key_ms`, `txpr_pre_drive_ms`).
- Test 59d94b6b, in `test_txprotect` `test_watchdogs`: "225 ms before drive-on, 25 ms keyed (17 m step 17): no NO_SWR". Passes on #86 (`test_txprotect: ok (0 failed)`). Built against the image's watchdog (#86's `txprotect.c` with `pre` forced to 0, the only watchdog line #86 changed), it fails, together with #86's own pre-key checks (8 checks fail).
- Not known: what made the gap before drive-on 225 ms or more (#86 report, item 1). The drive-on SysTick in the key-up record would settle it; no radio read can settle it on this image.

## Case 2: 40 m step 19, first try (16:59:05Z), no key-up counted
- `steptable.log`: "step 19: keying 5 s" at 16:59:05, "no new key-up read" at 16:59:13 (key-ups 41, record still step 18's). The step was set and checked first (state: FM, 7.165 MHz both sides, step 19). The retry at 16:59:50 keyed.
- The answer that would settle it was thrown away: `steptable.py` calls `link("ptt", KEY_S)` and discards its output, which holds `link.py`'s "radio reports PTT off: reason R txcheck T" line. And `link.py` ignores every PTT_STATE off that comes in the first 0.5 s.
- From the firmware (c822fb54, `opctl.c` `ptt()`, `oproto.c` `link_frame`): every way the radio refuses a link PTT answers at once with PTT_STATE off and a reason: not in control (LISTEN_ONLY), `need_off` after an unasked drop, TX or a TX request already on (OTHER_SOURCE), the TX policy or `protect` refusing (TX_CHECK with its txcheck code), and a key-up not seen in TX within 500 ms (`OPCTL_TX_WAIT_MS`, TX_CHECK). `link.py` repeats PTT on every 250 ms, so a refusal lasting under 0.5 s would have keyed on a later repeat; one lasting longer makes `link.py` stop at about 0.5-0.75 s.
- Timing: the failed try took 7-9 s from request to record read (whole-second stamps), like every keyed step (8-9 s). A refusal stopping `link.py` early, or no HELLO_ACK (it exits after 3 s), would most likely have been shorter. Most likely, not proven: the time of one SWD read is not logged. That points away from the refusals above and toward a case where the radio sent no off at all for 5 s: PTT repeats taken as keep-alives (`l->ka.keyed` set) with no key-up, or a key-up the record did not count. Neither is found in the code read here.
- Cause: not known. Runner, link or firmware cannot be told apart from these records.
- What would settle it: make `link.py` print every PTT_STATE (with its time, from the first one) and make `steptable.py` keep `link.py`'s output in its log, so a repeat names its reason on the next TX session the owner OKs. Right after a miss, receive-only SWD reads: `pmr171_hop_diag.ptt_refused` and the txrefuse record. No receive-only row reproduces the miss: every link PTT is a TX request.

## Fixes
- Firmware: none. Case 1 is fixed by #86; this branch adds its exact test. Case 2 has no cause found.
- Runner: none on this branch. The scripts at fault (`steptable.py`, `link.py`) are in the coordinator's scratchpad, not in the repository; `tools/swd/link.py` does not exist here. Their fix is the logging above (the coordinator's to make).

## Tests
59d94b6b: `test_txprotect` ok (0 failed); the same test built against the image's watchdog: 8 checks fail, the new one among them. Full host suite not run (brief).

## Build
None: no firmware change.

## Defaults, dependencies, permissions
No new settings or defaults, no dependencies, no permission changes. Docs made out of date: none.

## Next
Draft pull request against `txprotect-trips`. Next step: the logging change to the coordinator's `steptable.py`/`link.py` before the next TX session.
