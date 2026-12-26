# vu-join: one branch for 2 m and 70 cm transmit, still switched off

26 Dec 2026, branch `vu-join` from `bc1c3dd6e`. No radio, no key-up. **Every V/UHF key-up is still refused**: `PMR171_VU_CONFIRM` is 0 and each hold behind it is as it was. Parts 1 to 4 of the job are in; parts 5 and 6 are not started (Next, at the end).

## 1. `vu-drive`, in `6b2231fe4`
Merged without a conflict: the drive rule, the meter's table by band, the false SWR's mend (`vu-drive.md`).

## 2. #333 (`vu-pra`), in `93d572367`
In:
- The drive factor by power step on 2 m and 70 cm, FM only, and no drive for a board, band or mode with no row.
- Refusal 70 (V/UHF in a mode other than FM) and 71 (the SWR sweep with split on), in the firmware, the web app and `protocol.md`.
- Every TX pre-check asks at the frequency the key-up will use (split's TX VFO, then XIT): the keyer, CW text and beacon, RTTY and PSK text, Olivia, FT8, JS8, TUNE, A-CALL, Bluetooth and the link.
- The tuner's power-off while keyed unkeys first, then puts the user's mode back. The digital mode box does nothing while keyed.
- The two mends that came after it: the receive-only include and `test_spur`'s stand-ins.

Master's form kept, where both had one:
- The wire codes: 65 and 66 as on master, 70 and 71 put before 72.
- CW and Olivia: master's sideband rule and its Crypt check stay, with #333's frequency.
- `RadioManagement_SetBandPowerFactor`: #333's V/UHF branch now takes the frequency master's 10 m window takes, so XIT counts there too.
- The Makefile's test rules, with #333's flags added; the time limits stay at 300 s.

Left out:
- `txsw_vu_ref` and `txsw_vu_ref_match`, with their test: a table of one unit's keyed values. Nothing in the firmware called it, and it means something only on that same unit.
- `docs/reports/vu-pra.md`, for the same values.

One test's count changed: `test_ambench` counts the places that write the drive factor, now 6 for 5. The new one has AM's map made after it, by the same caller as the others.

## 3. The unkey, in `f9098da57`
- On 2 m and 70 cm the carrier goes down before anything else at the unkey, and before the receive tune changes the path.
- When the BK4819 didn't hear that write, it is tried again once a main loop turn for 2 s, then the receive writes follow. After 2 s the screen says "CARRIER MAY STILL BE ON, TAKE THE SUPPLY OFF", and says it again to the restart. Key-ups stay refused until a restart either way, as before.
- HF's unkey is unchanged.
- Not taken from the bench branch: there a failed write during a V/UHF *key-up* also refuses every later key-up. The brief didn't name it. For the TX review.

## 4. What the bench found on the meter, in `cc733f7f9`
**The first 200 ms on 2 m.** `settle_ms` in the meter's table: 200 on 2 m, 0 on 70 cm. A result with any read from that time is none for the watt limit, neither over nor under. The SWR trip, the TX timer and the rest take it as before, and the limit counts from the first result after it.
- So a 2 m key-up shorter than 200 ms is never seen by the watt limit.
- The drive rule still takes those results. On 2 m it has no known control yet, so it does nothing there. When it gets one, the first results would send it to the lowest level for the rest of the key-up. **That row must come with the same wait.**

**The false SWR at low power.** Reflected still counts from 66 up, over the full rest, so nothing real reads lower than it did. New: from 66 to 72 counts the average of the last 8 keyed results (about 0.4 s) decides, for both sides. One noisy result reads as none. A steady one reads whole from the first result, and one dip under the cut no longer clears it. From 72 counts up one result is enough.

On 70 cm, by calculation from the table's 30 counts a watt (reflected isn't measured yet):

| Forward | A good load with the bench's counts | The least SWR that can read | Under that, the screen shows |
|---|---|---|---|
| 1 W | none reflected | about 2.6 | no SWR, not 1.0 |
| 2 W | 1.0 | about 1.9 | 1.0 |
| 5 W | 1.0 | about 1.5 | 1.0 |

- A true 3:1 reads as about 3 at all three. If it starts in the middle of a key-up at 1 W, it reads up to 8 results later than before.
- **What the detector can't show:** at 1 W, SWR from 2 to 2.6 is under the cut, as it was before. Until now the screen said 1.0 there; now it shows no SWR, and the trip can't act on it. Under 1.8 W on 70 cm the trip at 2 is not a full protection.

## Tests
- Run on the working tree just before each commit, not again on the commit. After part 2: the 120 host tests that use a changed file, 0 failed. After part 3: its 18, 0 failed. After part 4: its 58, 0 failed (`test_tune_glue` needed a stand-in, in the commit after).
- New: `test_txc_glue` (carrier first, 1.5 s and 2 s without an answer, HF as before), `test_meters` (1, 2 and 5 W: a good load, 3:1, dips, a start in the middle), `test_meters_glue` (200 ms on 2 m, none on 70 cm, the warning), `test_txprotect` (the watt limit takes nothing early, the SWR trip does).
- The firmware's syntax with the ARM compiler: plain, dev and receive-only, 181 files each, 0 with errors, on `cc733f7f9` (after it only a test and this report changed).
- `web/test/oproto.test.js`: 23 pass, 0 fail.
- Not run: undone forms of parts 3 and 4, the other web tests, panelsim, a firmware build, the full suite, anything on a radio.

## Next
1. Part 5. A table by model, band and mode in `txswitch.c`, FM only, read by `Pmr171TxSwitch_VuModeRefused` and its span form. Then have `Pmr171TxPolicy_CheckTx` (`pmr171_txpolicy_glue.c`) ask it last, after its own answers. Every sender already asks that function, so the keyer, CW text, RTTY and PSK, Olivia, Hell, WSPR, A-CALL, the JS8 page, TUNE and the CAT key-up get 70 from one place. A new `TXP_REFUSED_VU_MODE = 70` outside `TXP_RESULT_COUNT` keeps the wire code right where the number is sent as it is (the link, the keyer); `txr_from_txp` and `txp_reason` need a line each.
2. Part 6. The I/Q balance above 30 MHz (`audio_management.c:178`, `origin/vu-superhet`), and the drive factor's allowance for it worked out again when a put-off tune lands after the key-up. First check whether the release has that allowance at all: it was not looked for here.
3. The test that keys every mode on 144-148 and 430-450 MHz as shipped and finds nothing driven; undone forms of parts 3 to 6; changelog lines; the other web tests; `panelsim/check.py` once (new stand-ins are in `stubs.c`, not compiled yet).
4. For the bench, as in `vu-drive.md`: the reflected counts a watt on both bands, and 2 m's power control.
