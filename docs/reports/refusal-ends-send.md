# refusal-ends-send: a refused key request ends the sender that asked

22 Dec 2026. Branch `refusal-ends-send`, from `origin/master` at 9dbee000e. No radio, no TX.
From the TX integration review's M1: refusals made outside the TX protection only noted their reason, so a send that kept asking could key by itself once the condition cleared.

## Findings on master (9dbee000e)

| Sender | Asks again after a refusal? | Late key-up | Evidence |
|---|---|---|---|
| CW text and keyer macros in CW (UHSDR's buffer, `cw_gen.c`) | Yes, at each character, from the audio interrupt, in receive too (`CwGen_CheckDigiBufferState`, cw_gen.c:625; audio_driver.c:3048) | Confirmed: the next character keys once the refusal clears | `test_refusal_send`, before the fix: every one of the 46 refusal reasons keyed by itself |
| RTTY and PSK text (a macro, ui_driver.c:7485; TEXT_SEND targets 2 and 3) | No: one request; nothing reads the buffer in receive | None by itself; a macro's text stays queued and goes out at the next key-up from any source (TEXT_SEND's own glue empties it after 1.5 s) | `test_refusal_send`, before: 8 characters still queued for every reason |
| The keyed move's unkey (`RadioManagement_ChangeFrequency`: the TX check, off the key-up's band) | It never noted a refusal, so nothing ended the CW text | Confirmed: the next character re-keyed at the old dial, or on the new band | `test_refusal_send`, before: 2 key-ups in both move rows |
| TEXT_SEND CW (`pmr171_cwtext_glue.c`) | No: one request, dropped after 1.5 s without TX | None | read only |
| FT8/FT4 (`fx_run.c:131`), APRS (`pmr171_aprs_glue.c:263`), voice keyer (`pmr171_keyer_glue.c:374`) | No: each stops when its request clears without TX | None | read only |
| Olivia | not read | not known | |

Every key-up refusal on master goes through `Pmr171TxRefuse_Note`: the TX check (TX lock, the TX range, the region), CW practice (60), the tuner's late wait (62), broadcast FM, a failed switch (54), the path check, TX disabled, Hop, Crypt, 45 to 59, a request from an interrupt, the receive-only image, and the keyed recheck when TX lock or the range changes while keyed. Trips already end the sender in the protection glue and are unchanged.

## The fix (ee0a2fbbc)

- `Pmr171TxRefuse_Note` (pmr171_txrefuse_glue.c) calls `CwGen_AbortSending()`: the CW text, a keyer macro or the RTTY/PSK buffer ends at any refusal, present or future. Not in the receive-only image, where nothing keys.
- The keyed move's unkey calls `CwGen_AbortSending()` too (radio_management.c, one line): it doesn't pass through Note on master.
- Default chosen: the buffer has no record of whose request was refused, so any refusal ends a queued buffer send, a refused mic PTT included. That direction only removes key-ups. The tuner's wait (fix-104-1, the request held while relays settle) is not a refusal and is unchanged; its late refusal ends the send.

## Open pull requests

No open pull request touches `pmr171_txrefuse_glue.c` or `.h`. A trial merge (`git merge-tree`) of ee0a2fbbc with each of `pa-derate` (#299), `chan-txoff` (#251), `relay-rest` (#255), `batch-1` (#287), `relay-follow` (#283) and `protect-forced` (#73) gave no conflicts.
Once merged, their codes fall under Note: #251's 64 (its key-up refusal, and its channel TX-off unkey, which calls Note in its diff), #255 and #283's relay codes (62, 63 and the pins reason, Note in `RadioManagement_TunerHoldsKeyUp`), #299's protection key-up refusals (Note through `why`; its own `abort_send` call is then a second, harmless one).

## Tests (on the tree committed as ee0a2fbbc)

| Binary | Before the fix | After |
|---|---|---|
| `test_refusal_send` (new) | 238 checks, 94 failed | 238 checks, 0 failed |
| `test_txrefuse_glue` | | 47 checks, 0 failed |
| `test_pttwait` | | 0 failed |
| `test_txchain` | | 15 checks alone, 102 pairs, 0 failed |

The "before" run built the new test over master's glue and radio_management.c (Makefile variables `TXRG_SRC` and `RM_SRC`). The runs were made on the working tree, then committed with no change; they were not re-run on the commit because /home fell to 974 MB free (under the 1 GB limit).
`test_txrefuse_glue.c` gained only a stub for `CwGen_AbortSending`; no assertion changed. Dependencies added: none.

## TX integration review 2: M1 and L1 (refusal-ends-tune, 22 Dec 2026)

- M1, the SWR sweep: not real. sws_tick keys from PH_KEY into PH_SETTLE; the glue asks RadioManagement_Tune(true)
  once, and a refusal leaves `keyed` false, so the next tick stops the sweep (SWS_STOP_UNKEYED; a txprotect
  refusal SWS_STOP_PROTECT). New test 94c7c8a89 (test_swrsweep: a refused key-up, asked once, stopped) passes
  on the sweep as it is. The tuner's tune did ask again: fixed on #233 (2533b7b92), which needs nothing here.
- L1: Note's header (6e642e70c) now lists what passes there and what doesn't (the keyed move's refusal, the
  pre-checks of the TUNE key, the Bluetooth mic, the link and A-CALL), so each refusal keeps its one code.
  A comment only: no test.
- Firmware build on 6e642e70c (tools/build-uhsdr.sh firmware-pmr171): rc=0, errors=0, warnings=36. test_swrsweep on 94c7c8a89: 66 checks, 0 failed.

## Batch merge: #166 (22 Dec 2026)

- Merged #166's approved head 563fb90f (`sweep-settle`) in 56d620c32, as Aram's batch terms ask: #166 goes first and conflicted here in `firmware/test/test_swrsweep.c`, in the rig model's `tick`. Resolved by keeping both: #166's landing model (`on_hz`, `nt`) runs first, then this branch's refused key-up (`asks`, `refuse_n`).
- On 56d620c32: test_swrsweep 307 checks, 0 failed; test_refusal_send 238 checks, 0 failed; test_txrefuse_glue 47 checks, 0 failed; test_txrefuse, test_txprotect, test_meters, test_tune_glue, test_txcarrier ok.

## Not done

- Firmware build not run: /home under 1 GB free, and another job's `build-uhsdr.sh firmware-pmr171` was running. Next: in this branch's worktree, `tools/build-uhsdr.sh firmware-pmr171`.
- Olivia's sender not read. The main loop's key-up is a model in the test; the cuts are the fork's own text.
