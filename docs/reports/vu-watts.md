# vu-watts: power in watts on 2 m and 70 cm, and five tests #469's second look asked for

28 Dec 2026, branch `vu-watts`, from `vu-70-side` (`a41dc7009`). No radio, no probe, no firmware build. Transmit on 2 m and 70 cm is shut by the same constants as before, and watts show there only where the radio already shows a power row (`Pmr171TxSwitch_VuLeastW` over 0), so as it ships a user sees no change.

## 1. The five tests, and the order of a keyed move (`65d811ce7`)
- On the IF path a keyed move now writes the lower factor, waits 2 ms (two sound blocks are 1.33 ms; a static assert holds it to the block rate), then writes the new frequency. HF, and moves that don't lower the factor, have no wait. The codec's own delay is still not known; about 0.67 ms is left for it.
- Tests in `test_txc_glue.c` and `test_txrxswitch.c` for the review's five broken copies. Each was undone in a copy of the tree, with two more for the wait: 7 of 7 caught. HF writing 0x36 was missed at first; its test now starts from a level over 0.

## 2. Watts on 2 m and 70 cm
**The rule** (`txcarrier.c`): `vu_tops`, one top a band, 5 W on both; `vu_chip_w`, the watts read at each BK4819 level; `txc_vu_stop` and `txc_vu_fit`.

| Band, sound | Least | Stops | Why |
|---|---|---|---|
| 2 m, all | 2 W | 2, 2.5, 3, 3.5 W | the drive rule aims at 3.5 W at most (`TXC_VUF_AIM_W`), under the 5 W top |
| 70 cm, narrow FM from the mic | 3 W | one: about 3.9 W near 446.000, else about 5 W | the BK4819 settles at its first level of 3 W or more; only 430.010, 446.000 and 449.990 were read |
| 70 cm, the rest | 3 W | 3 W, to 3.5 where the curve gives it | the IF path's curves (vu-70-side) |

- `vu-watts.md` names 2.2, 5.7 and 6.9 W for 70 cm too. 2.2 is under the least; 5.7 and 6.9 are over the 5 W top. All are in the table.
- **When the top goes up**, `TXC_VU_TOP_W`, `TXC_VUF_AIM_W`, `TXC_VUF_TOP_W` and `TXC_VU_CAP_W` must go up with it, and `txc_vu_next` needs the levels' own ratios: it climbs only when x1.85 still fits, so 5.7 W asked at 446.000 would give 3.9.

Code `a601cbed1`, app `04bb1df72`, protocol page `ec12fb384`.

**The setting** (`pmr171_eepromcal_glue.c`): store id 503 (from `codes.md`), 2 m in the low byte and 70 cm in the high.
- Watts set on a band are that band's alone. HF's figure and the step beside it stay, so an older build reads what it did.
- With none set there, the band takes HF's figure, held to what it can give ("about 4W MAX").
- A step set by hand, on any band, clears both. On a channel, its own power or what is set while on it counts alone (`pmr171_vu_chan`), and the VFO's three figures come back after it.
- A figure under the least is kept, and the least goes out, in every mode: "about 3W MIN".
- Watt protection, a heat or duty hold and a protection's cap each lower the target, and are never raised to the least (section 6).

**The app and the link**: no new message, field or capability bit. STATE's three watts fields are the band's own there, with "about". A figure over the top is held to it. The app's box stops at the band's most and says the least. The library reads the same fields and needed no change. An older radio sends 0 for the most, and the app shows what it did. CAT's percent goes through the same setter.

## 3. What waits on the bench
| Figure | Where | Bench row |
|---|---|---|
| 2 m narrow FM by the BK4819 (question 195) | `vu_chip_w`, the row at 0 W, and a `TXC_VU_NARROW` row in `vu_bands` | vu-bench-10, row 30 |
| Both tops (question 196: 15 and 8 W) | `vu_tops` | reflected's counts a watt, and the 12.0 to 15.0 V readings |
| Both leasts | `VU2M_LEAST_W`, 70 cm's `least_w` | reflected's counts a watt |
| 70 cm by the BK4819 away from 446.000 | `vu_chip_w` | no row asked for yet: levels 0 to 2 at 430, 435, 440 and 449.99 |

## 4. Tests
On `ec12fb384`: 63 host programs, 18 app tests, ARM syntax 0 errors, and 15 broken copies, all caught. On 2 m a made-up radio at 0.85, 1 and 1.23 times the bench's watts settles within a tenth over each stop by the meter, the drive rule's own margin (`TXC_VU_DOWN`), and never aims over it. Section 6 has the last counts.

## 5. The TX review's findings (28 Dec, second job)
Code and tests `77b5fd400`, protocol page `a622b5196`, more tests `230c73756` and `b260ecb22`, `master` (`54019f958`) merged in `6974b8399`: 29 commits, no conflict. Still switched off.
1. **A channel with no power of its own.** The knob, a step, the link and CAT's percent now set the channel's power there, as on HF. `Pmr171ChanUi_Applied` says a channel is applied; a scan from the VFO is not one. `rem_apply` reads the mark before the apply, so a computer's 3.5 W goes out as 3.5 W. When a computer's next move leaves the channel, what it set goes on in the VFO, as it did on HF: watts as that band's own (`Pmr171EepromCal_VuOver`), a step on every band.
2. **430.010 MHz**: not settled here, see section 6.
3. **Speech under the least.** One rule for every mode, the one a steady carrier had: a power set under the band's least, in watts or steps, is raised to the least (`vu_raise`). Kept lower for speech: a protection's cap and a heat or duty hold, which are applied after it.
   - What it did to a limit, a hold in steps, and 449.990 MHz: section 6.
4. **Where no level was read near**, the words are "3 to 5W". After a key-up near there, with the same figure and by the BK4819, they are its reading. A channel's row in the list always shows the range. The link has one number, so it tells what the rule aims at. In steps the words are as before ("~5W" at step 25), so they can still say more than goes out there.
5. **The 13 broken copies**: all 13 are caught now, and 18 more of the new code. The key-up by the last keyed band's figure needed both bands ready (`test_vu70g2`), and shows in the factor asked before a key-up; in the key-up itself the frequency is already the new one. The beacon copy is harmless today (beacons are refused on V/UHF) and has a test all the same.
6. **Low findings**: a power range over 1, or a board not known, runs V/UHF on steps and says so. The red mark goes by the band's own figure, on the main screen and the Power panel; no test covers those two lines. Row 989 has its line in `docs/protocol.md`. None is left.

**Two checks changed, by point 3's rule**: "in steps: as before" (`test_txc_glue.c`) asked step 9, 2.3 W, of 70 cm; it asks step 14 now, and step 9 is checked to give 3 W. "USB at 1 W after it" expected a start under 1 W on 2 m; it expects the start for 2 W now.

**HF, 10 m, 6 m** against `master`, each tree's own glue, output compared byte for byte: 32,256 settings (12 frequencies, and 2 m and 70 cm shut as they ship; 4 modes, 3 power ranges, 2 supplies, on a channel and off) and 1,296 key-ups with their moves, readings and writes: the same. No receive code changed; the channel page's own tests pass.

## 6. The second look, and limits that hold (28 Dec, third job)
Points 1 to 3 are faults in the mends, all behind the switch, mended in `7c5d91132`, each with a test that fails without it.
1. In steps, a heat or long-sending hold in speech was raised to the least: its level comes in the place of the step set, and `vu_raise` took it for the user's. Held to step 1, 2 m aimed at 2 W and 70 cm at 3 W, not 1 W.
2. A Watt protection limit under the least was raised to it in speech too (the brief's point 2).
3. A power a computer set on a channel went to the band its next frequency was on, not the band it was set on: 15 W set on an HF channel, then 146.520, made 2 m's own figure 5 W, by the code. The computer's frequency is on the dial before `rem_apply` reads it. The old test left the dial still; it moves now.
4. **The two changed checks** of section 5 are right for a power the user sets: step 9 and 1 W are settings, and the screen says MIN. No fault was written into them, but neither tried a hold in steps, which is how fault 1 passed.
5. **HF, 10 m, 6 m with the switches at 0**: nothing found. The new code asks for a V/UHF row first and has none there. The byte-for-byte comparison of section 5 was not run again.

**What HF does today**: watts over Watt protection can't be set and are never aimed at; a step over it keys, and trips. A hold takes the power down and the key-up goes on. A tune that needs more than either allows is refused ("Tune needs 5 W: see Watt protection", "Tune: wait, PA cooling").
**2 m and 70 cm now**, watts or steps, speech or carrier:
- A limit under what goes out there: no TX, code 83, "TX off: watt limit 1W, needs 3W". The test of the refusals' words wants "TX off: " first and 32 characters at most, so the brief's longer words don't fit. The need is said in whole watts, as the limit is set. The power row says "1W, no TX". What goes out counts the BK4819's lowest level where it was read: 4 W is needed at 446.000 (3.86 W), 6 W at 430.010 (5.45 W).
- A hold under it: no TX, by the hold's own reason, "duty limit, PA cooling" (66) or "PA too hot" (34).
- Either one coming while keyed: a steady carrier ends (79, too little power for a bad SWR to show); speech goes down with it, as on HF.
- **For the owner to know**: the long-sending hold is step 10, 2.5 W here. So on 70 cm an FM over ends when the budget is reached (150 s keyed in the test), and the next waits until it recovers. On 2 m it goes on.
- Not changed: a step over a limit that is itself over the least trips, as on HF. Where no BK4819 level was read, more than the limit can go out until the protection trips.
- **449.990 MHz**: in speech the words, the link and a channel's row say what the drive's top gives by the curve (2.64 W was read there), with MAX or MIN by the figure set. A steady carrier still asks for 3 W and ends if the top doesn't give it.
- **Tests** on `31ca546d8`: 77 host programs (every one that builds from a file this job changed), 41 app tests, the library's refusal words: all passed. ARM syntax since `8d0149c36`: passed. 19 broken copies: all caught, one of them only by a check added for it in `b74e33cb8`, on which the programs built from that file passed again. Not run: the full suite, the panel simulator. The build of `8d0149c36` passed; this head's is queued.

## 7. Before the switch
- **430.010 MHz, narrow FM by the BK4819: 5.45 W at its lowest level** (`vu_chip_w`, vu-bench row 12). That is over the 5 W top, and there is no lower level. A radio 10 % stronger gives 6.0 W, where the key-up ends. It needs a lower drive there, or that end of the band refused. The supply it was read at is not known here. Bench rows 36 and 37 (`vu-bench-10`) don't settle it: they are the IF path at 430.010 and from 433 to 446 MHz. Row 38 is 449.990's top.
- Section 3's readings, and levels 0 to 2 on 70 cm away from 446.000, which also end the "3 to 5W" words there.

## Next
The firmware build and the merge check. Then the bench rows above. After the switch: the panel simulator's power scenes with watts on V/UHF, and the manual's transmitting chapter.
