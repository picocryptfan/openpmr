# own-tuner: the radio's own tuner finds a match on a real antenna (30 Dec 2026)

Branch `own-tuner`, onto `stock-day`. No radio, no probe, no firmware build.
Marks: **R** read in the stock's code, **F** read in ours or in a record, **S** a sum or an inference of mine, **T** run in a host test, **?** not known.

## Why it never matched
1. **Too little power** (F). The search of 30 Dec keyed step 12 in CW: 0.20 to 0.245 W forward on the stock's scale, under the 0.25 W it needed. Ten sets were thrown away, then "too little power".
2. **Half of the search had no capacitors in** (S, from R below). Our two configurations were 0x8 and 0xC. The image on the radio searched 0x8 first. By the stock's own use, 0x8 is the coils alone.

## What is in
| Item | Change | Commit |
|---|---|---|
| 3 | The searches use 0xC, then 0x0. 0x8 stays in the table as side 0, only so that matches stored with it still mean the same | 9f0008d9e |
| 4 | The stock search stops at SWR 2.0, or at the user's limit when that is lower. A bypass over that is searched too | 9f0008d9e |
| 4 | Nothing within the user's limit: the best set stays when its SWR is 90 % of the bypass's or less, and 8.0 at most. It is stored only under the SWR trip's cap, as a recall asks | 9f0008d9e |
| 5 | The end says why, with the SWR | 9f0008d9e |

## Item 3: the relays against the stock's code
| What | Stock (R) | Ours |
|---|---|---|
| Which relay is which value | Table `0x080e9d44`: relays 4 to 11 are 160 to 4000, 12 to 19 are 15 to 1200, each with its base code | The same, all 20 |
| Which way each works | Groups 0 and 2: base code for 0, base + 1 for 1. Group 1 (coils): the reverse (`0x0805cd8e`) | The same |
| Bypass | Relays 0, 1, 3 at 1, relay 2 at 0 (0xB) | The same |
| First searched | 0xC: the tune passes 0 to the search | The same since 68d192ebc; the radio's image was older |
| Its other side | 0x0, with argument 1 | Was 0x8: **wrong**, mended |
| After a coil's pulse | The strobe stays low until the next pulse, so the coil may still be driven while it reads | Ended after 10 ms |

- 0x8 without capacitors: the stock's test page (`0x0805d3b0`) steps the coils alone with 0x8, the capacitors alone with the bypass, and both only with 0x0 and 0xC. **Read in code; that the capacitors are out with 0x8 is inferred.** Which of 0xC and 0x0 is the antenna side: ?.
- **L 0x01 and 0x02 reading all reflected is not explained by the table** (what may be: `coil-check.md`). They are the 160 and 200 coils in the stock's table too. One steady antenna fits the other six coils and the bypass to about 0.03 to 0.05 in reflection (S), and by it both should read close to the bypass.

## Item 4: what the stock does, and what I'd set
- The stock leaves alone a bypass within 5 % of VSWR-TUNER, 3.0 by default (R). It takes 0.1 x forward off the reflected power first, so its 3.0 is about 3.9 by the raw reading (S).
- It also ends at the first capacitor that doesn't help: on band index 0 and 1 always, elsewhere with a bypass of 8.0 or less (R, `0x0805d704`). Ours goes on through both sides.
- I'd leave "Tuner accepts SWR" at 3.0. It now says only what counts as matched, and what a stored match may read; the search aims under 2 by itself. "Auto tune at SWR" is 2.0 by default already.

## Safety
It touches transmit. No power, time limit, trip or protection is changed by this branch's own commits. More sets are read when the first is only within the limit, inside the same 20 s. A set kept over the user's limit can still trip a normal send, as the bypass would.

## own-tuner-2: the review's mends, and a coil that reads open (30 Dec 2026)
Branch `own-tuner-2`, onto `stock-day`. No radio, no probe, no firmware build. **S** and **T** as above. Each test failed without its mend (T).

| What | Commit |
|---|---|
| A later finish that is worse no longer replaces a better one | 6adfb5261 |
| A set kept but not stored stays in at the next step of the dial | ca28a50c1 |
| A bypass where nothing reflected shows at 1 W is read once more at the finishing power, and searched when that is over 2. One that shows over 3 at 1 W never gets more. One lost on the way up is judged by that reading, not by what 1 W showed | 8259bf24f |
| "SWR under 1.6" where nothing reflected shows | 772e965ee |
| "No match under 8.0, tuner out", "Barely better, tuner out: SWR 2.9", "Protection tripped: SWR too high" | 03f396a88 |
| Tests for the review's five uncaught pieces, a bound on every set kept over the limit | 9eb8af487 |
| An open coil is left out; a stored match with it stays out, and stored | 116f1943f |
| The note on Settings, "Tuner state" | e754a4986 |

- One of the five can't be caught, because it changes nothing: the best set must read 90 % of the bypass or less, so with the bypass inside the limit it is inside too (S: only a limit under 0.9 would differ).
- **An open coil**: without a capacitor, a set is the antenna with a reactance before it. From one reading follows the most that can come back from another (S). A set where all comes back (0.97 or more) and at most 0.85 could: a coil in it is open. No reading of any other set with the network in is good: nothing is left out.
- The stock search needs no extra reading. The long search reads one coil alone, twice at most in a tune, when a set holds several: about 1 W, inside the same key-up rules.
- Not told: the biggest coils on the higher bands, where all may well come back; in the long search a coil that only comes in with every other. An outside tuner that moves during a reading can make a good coil look open: it is then out until the next tune, and so are stored matches with it.
- A match in reach of a tune is still taken out when that tune starts. It is put back when it holds an open coil and the tune stores nothing; a new match for that frequency replaces it.
- Left as it was: the long search doesn't read the bypass, and still says "Nothing better" of it.

**3000 made-up antennas** (T, the review's simulator, 80, 40, 20 and 17 m, limit 3.0), before the open-coil change and after:
| Search, coils | Matched before | After |
|---|---|---|
| Long, 40 s, all good | 1875 | 1875, every set the same in the same order |
| Long, 160 and 200 nH open | 275 | **1406** |
| Stock, all good | 1469 | 1469, every set the same in the same order |
| Stock, 160 and 200 nH open | 1506 | 1509, 31 sets instead of 33 |

With all the mends the stock search ends at 2.0 or under on 569, where it was 524. One key-up is 1.25 s at most, a tune 20.0 s.

**Drain sum when the finish turns out all reflected** (S: supply + 24 x the root of the watts over the band's full power; nobody has measured it). The hold by the supply was in already (`tsg_limit_w`): nothing was added but the test, `test_drain`, on two radios' step tables from 0.7 to 1.65 times.
| Supply | Most the rule allows | 160 m | 80 m | 40 m | 20 m | 17 m |
|---|---|---|---|---|---|---|
| 13.2 V | 5 W; 4.8 on 160 m | 28.9 V | 27.4 | 25.7 | 27.1 | 26.0 |
| 14.7 V | 5 W; 4.0 on 160 m | 29.0 V | 28.9 | 27.2 | 28.6 | 27.5 |
| 15.0 V, the worst | 5 W; 3.8 and 4.9 on 160 and 80 m | 29.0 V | 29.0 | 27.5 | 28.9 | 27.8 |
| 16.8 V, the most a tune starts at | 2.5 W | 28.1 V | 26.8 | 25.6 | 26.6 | 25.8 |

**Tests** on e754a4986, 0 failed in each: `test_tuner` 428615 checks, `test_tunewire` 9337, `test_tunestage` 3753609, `test_tuner_glue` 12863, `test_tuneoff` 4486, `test_tune_glue`, `test_keygate_glue`, `test_relaytry`. ARM syntax: 0 errors. Changed on purpose: a good antenna gets one reading at up to 5 W (`test_tunewire`, `test_tuner_glue`). Not run: the drawn Tuner page, the full suite, a firmware build.

**Next**: the merge check with the drawn pages, the `fw` build, then the run on 40, 80, 20 and 17 m.
