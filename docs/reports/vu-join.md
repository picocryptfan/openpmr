# vu-join: one branch for 2 m and 70 cm transmit, still switched off

26 Dec 2026, branch `vu-join` from `bc1c3dd6e`. No radio, no key-up. **Every V/UHF key-up is still refused**: `PMR171_VU_CONFIRM` is 0 and each hold behind it is as it was. All six parts of the job are in. What is left is the bench's (Next, at the end).

**1. `vu-drive`, in `6b2231fe4`**: merged without a conflict: the drive rule, the meter's table by band, the false SWR's mend (`vu-drive.md`).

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
- `txsw_vu_ref` and `txsw_vu_ref_match`, with their test and `docs/reports/vu-pra.md`: a table of one unit's keyed values. Nothing in the firmware called it, and it means something only on that same unit.

One count changed: `test_ambench` counts the places that write the drive factor, now 6 for 5. The new one has AM's map made after it, by the same caller as the others.

## 3. The unkey, in `f9098da57`
- On 2 m and 70 cm the carrier goes down before anything else at the unkey, and before the receive tune changes the path.
- When the BK4819 didn't hear that write, it is tried again once a main loop turn for 2 s, then the receive writes follow. After 2 s the screen says "CARRIER MAY STILL BE ON, TAKE THE SUPPLY OFF", and says it again to the restart. Key-ups stay refused until a restart either way, as before.
- HF's unkey is unchanged. Not taken from the bench branch: there a failed write during a V/UHF *key-up* also refuses every later key-up. The brief didn't name it. For the TX review.

## 4. What the bench found on the meter, in `cc733f7f9`
**The first 200 ms on 2 m.** `settle_ms` in the meter's table: 200 on 2 m, 0 on 70 cm. A result with any read from that time is none for the watt limit, neither over nor under. The SWR trip, the TX timer and the rest take it as before, and the limit counts from the first result after it.
- So a 2 m key-up shorter than 200 ms is never seen by the watt limit.
- The drive rule waits the same 200 ms, since `27f4d85ce`: it starts at its lowest level and stays there until the detector has settled. On 2 m it has no known control yet, so it does nothing there today.

**The false SWR at low power.** Reflected still counts from 66 up, over the full rest, so nothing real reads lower than it did. New: from 66 to 72 counts the average of the last 8 keyed results (about 0.4 s) decides, for both sides. One noisy result reads as none. A steady one reads whole from the first result, and one dip under the cut no longer clears it. From 72 counts up one result is enough.

- On 70 cm a good load reads 1.0 at 2 and 5 W, and a true 3:1 about 3 at 1, 2 and 5 W, up to 8 results later at 1 W when it starts in mid key-up.
- **What the detector can't show:** at 1 W on 70 cm an SWR from 2 to 2.6 is under the cut, as before. The screen said 1.0 there; now it shows no SWR. The trip can't act on it.

### The least power at which SWR 2 shows
From the counts, through the firmware's own `meters_power_vu`. SWR 2 is a ninth of the power reflected. The cut is 66 counts, and the detector rests anywhere from 56 to 64. **Reflected's counts a watt aren't measured on either band.** The table takes them as forward's; if they are half of that, every figure doubles.

| | 2 m | 70 cm |
|---|---|---|
| SWR 2 is sure to show something, within 8 results (about 0.4 s) | 1.8 W | **3.0 W** |
| The same in one result | 2.8 W | 4.8 W |
| A true SWR 2 at 3 W reads | 1.8 to 2.2 | 1.0 to 2.4 |
| A true SWR 2 at 5 W reads | 1.9 to 2.1 | 1.8 to 2.2 |

- So 70 cm shouldn't go under 3 W, and 5 W is the first round step where one result is enough. Even there a reading of 1.8 can be a true 2: read under 1.8 for "under 2".
- From 1.8 to 3 W on 70 cm the screen can show 1.0 at a true 2, when the detector rests at its lowest. A cut taken from the rest measured just before the key-up would close that. Not done: no brief names it.

## 5. The modes, in `096e02582`
- One table by model, band and mode, `vu_modes` in `txswitch.c`: FM only on both bands. To open a mode, add it to its band's row, with its case in `test_txswitch`. Its drive has its own row (`eepromcal_vup_factor`), and three texts say "FM only".
- `Pmr171TxPolicy_CheckTx` asks it last, so the key-up and every sender's check get refusal 70 from there. The chain's, the link's and Bluetooth's own questions are gone. FT8, JS8 and the sweep's whole span still ask before a run starts, from the same table.
- What changes: off FM on 2 m or 70 cm the radio now says 70 before 57 and the checks between them. The protection's and TX lock's reasons still come first. A keyed move from HF onto 2 m in such a mode unkeys and moves on, as before, and the link now hears why.
- TUNE and the tuner key CW, so on 2 m and 70 cm they are refused with 70 even from FM, as they were at the key-up before. For the bench plan.
- Two tests changed with it: `test_txp_glue` took USB on 144.2 MHz as allowed (now FM; USB is checked as 70), and `test_vumode_pre` expected the mode asked where the policy had already refused.

**As shipped, nothing is driven.** `test_unknown_board` now also keys this unit from all 26 sources, in 7 modes and the 3 TX ranges, every 500 kHz over 144-148 and 430-450 MHz: 27,300 presses, each refused with 57 or 70, with no pin, DAC, expander, relay, bias, codec or carrier write. Turning the switch on makes it fail.

## 6. The I/Q balance, in `c7a069ef6`
- **The release had no allowance for the balance in the drive factor**: only the bench branch did. And yes, a tune put off by the 50 ms rule brings the new band's balance in after the factor was set, on HF too. The factor itself is right by then; the balance could raise one side over it. At the rows' ends that is 4.7% inside the points, and without limit above 29.65 MHz.
- Now transmit's balance carries its own allowance: I to Q in the same ratio, neither ever over 1. So no balance, early or late, puts a tone over the factor. With no row set nothing changes. With a row at the end of its range about 9% less power goes out.
- Transmit above the last point set holds that point's value. Between the points it is UHSDR's line.
- **Receive is unchanged on every band, 6 m, 2 m and 70 cm too.** Its two rows are 80 m and 10 m, and someone may have set them by ear on 6 m with UHSDR's line. Holding could make that worse.
- Left: below the lowest point set, UHSDR's line still runs on. With only 10 m's two points set, 80 m gets a poor balance, but no more drive.

## Tests
- On `01dee98ad`: the 110 host tests that use a changed file, 0 failed.
- 35 undone forms of parts 3 to 6 and of the shipped test, in a copy: all 35 caught. `test_iqbal` is new (12,043 checks: 5 sets of rows, 100 band pairs from 160 m to 70 cm, each with the late balance).
- The firmware's syntax with the ARM compiler on `27f4d85ce`: plain, dev and receive-only, 55 files each, 0 with errors.
- `tools/panelsim/check.py` on `01dee98ad`: 273 of 273 scenes pass. Its main build had not linked since the first job (two stand-ins, mended there).
- `web/test/oproto.test.js` on `01dee98ad`: 23 pass, 0 fail.
- Not run: a firmware build, the full suite, anything on a radio.

## Next
1. The bench: the reflected counts a watt on both bands, 2 m's power control, and what a key-up under 3 W on 70 cm is allowed for.
2. The TX review of this branch, with the open point in part 3 (a failed write during a V/UHF key-up).
3. Then the drive's numbers, and `PMR171_VU_CONFIRM` last.
