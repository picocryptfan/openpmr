# test11-known: two known bugs of test.11 in the public text

Branch of PR #59 (draft). Text commits: `ed10db70`, `cf299bbd`, and the README catch-up after it (README.md known bugs, docs/public/release-notes-test11.md known issues). Docs only; no build, no tests, no radio. The release itself is not touched.

## What was added
Both bullets sit after the 40 m meter bullets, with the TX marker, in both files.

1. FM from 28 MHz (10 m): can give far more than a low power step asks for; don't key it on test.11; the climb is fixed in the next build (#36), the starting power isn't: step 1 can still give several watts.
2. A high Power meter scale can trip the SWR protection falsely at low power; if it happens, set the scale back to 100 and report; fixed in the next build (#30).

## Where the brief and the sources differ
- The brief says "a low power step can give about 20 W" on 10 m. No source the job read says that was measured; the coordinator's run record has it (16 Dec 17:43Z, FM step 1 on 29.000 MHz, about 21 W by the outside meter), added in df12d35a. Issue #15 holds a tester's report of about 10 W at a low step (version unconfirmed), and a second tester's supply hitting its 3 A limit at step 5 on 10 m. PR #36 says the loop could climb to the band's full level even at step 1, from the code. `docs/reports/power-run-16dec.md` has the 19 W on 10 m at step 25 and says the loop's target at step 25 is 20 W. The text says "from the code ... can climb to the band's full level, about 20 W on 10 m", and "I haven't measured step 1 on 10 m yet". Nothing says 20 W was measured at a low step.
- For bug 2, PR #30 gives the cause from a host check: at x23, noise counts read SWR 14 and counted toward the trip. It was not seen on the radio, and the text says so. "Set the scale back to 100" is my advice from the PR's cause (at x1 the floors are the stock's); no source states it as a workaround.
- Until-the-next-build advice for bug 1 is only "don't key FM from 28 MHz". Whether other modes on 10 m are affected is not known, so the text doesn't say.

## GitHub release body text for test.11's known bugs (for the coordinator to apply)

```
- FM from 28 MHz (10 m) can give far more power than a low power step asks for (issue #15). The radio's power loop there is steered by its forward reading, which reads far low, and from the code it can climb to the band's full level, about 20 W on 10 m, even at step 1. On 16 Dec 2026, on a later test build without the fix, FM at step 1 on 29.000 MHz put about 21 W into my antenna by an outside meter. On test.11, don't key FM from 28 MHz. Fixed in part in the next build: the loop stops at the step's share of the band's level, but a key-up still starts at the loop's lowest level, and on a tester's radio that gave more than 6.5 W at step 1 from the first cycle (issue #15). Until that is fixed too, expect several watts at any step on FM from 28 MHz, and from the code 6 m FM starts the same way.
- A high Power meter scale can trip the SWR protection falsely at low power. At a scale of 2300, noise at the radio's meter read as an SWR of 14 in the host tests, and that counts toward the SWR trip. A tester has seen it on a radio: on 16 Dec 2026, on test.11 with the scale at 5000, two 3 s FM key-ups at step 5 into a 50 ohm dummy load, on 80 and 40 m, both stopped on an SWR trip after about a second; the 40 m one's record showed SWR 14.00. If a low-power key-up stops on an SWR trip after you set the scale, set the scale back to 100 (the watt limit then acts on the low reading again, as above) and send me the readings. Fixed in the next build: the scale now applies after the meter's no-carrier and SWR floors.
```

The release body's other known bugs are not in this file: copy the rest from the notes' Known issues.

## Next
Coordinator: apply the release body text; decide whether the "about 20 W" wording stays until step 1 is measured on 10 m (rows in `docs/reports/fm-10m.md`).
