# coil-check: the tuner's two smallest coils read as nothing connected (30 Dec 2026)

Branch `coil-check`, onto `own-tuner` (cut at 7703c853a). No radio, no probe, no firmware build.
Marks: **R** read in the stock's code, **F** read in ours or in a record, **S** an inference of mine, **?** not known.

## 1. Is it our driving?
**Nothing found in our driving that could do this. One difference from the stock is left, and only a run on the radio rules it out: the stock still drives the coil while it measures, ours has let go.**

What the records show (F, four searches of 30 Dec: 40, 20 and 80 m twice; no failed relay write):
- Relay 4 or 5 in: all of it comes back, every reading, with 0x8 and with 0xC. Relay 6 in, by the same steps: 0.05 to 0.20 comes back, as with the bypass or less.
- After each of them the next set reads well again. So both relays do move, both ways, every time: a pulse too short, or one that went to another relay, would leave the path through (S).
- That leaves the "in" side of the two relays: the contact that should close, or the coil behind it (S). Which: ?.

The write order, step by step (R: `0x0805cd58`, `0x0805cbb4`, `0x0805cc00`, `0x0805cc70`; F: `expander_relay_pulse`; the image on the radio, 9fef6d851, has the same pulse, codes and planner steps):

| Step, relays 4 to 11 | Stock | Ours |
|---|---|---|
| Before a batch | 5 ms | none; one relay a 10 ms tick |
| Group select, exp 6 bit 13 | high | the same |
| Code, exp 6 bits 4-7 | relay 4: 0 in, 1 out; relay 5: 2 in, 3 out | the same |
| Strobe, exp 5 bit 10 | low | the same |
| Exp 6 bit 13 | low at once | the same |
| Wait | 10 ms (10 ticks) | 10 ms |
| Strobe back high | **not until a capacitor relay's pulse ends** | **at once** |
| Half a bus bit | 4 us | 5 us: if bit 13 low ends the pulse, ours is the longer |

- **The difference that is left**: the stock's search moves only coils while it compares coils (`0x0805d620` to `0x0805d650`), so the strobe is low through both its readings. If the strobe drives the coil, a weak contact is held closed there and not in ours. It lets go too once a capacitor is pulsed, so it would not make a bad contact good for a match (S).
- Relays 4 and 5 share everything with 6 to 11 but the code's value (F).
- **Another relay moved by the same pulse: no** (F). Group 0 (the configuration and the TX/RX codes 4 to 7) has its own strobe, exp 5 bit 14, high during the pulse; the low-pass relays are on expander 3, not written. Group 2 shares bit 10, and its last code is still there: that capacitor relay is pulsed again to where it already is. The stock does the same.
- In CW on HF, bit 14 is held low with code 5 from the key-up (R, F); the search's first configuration pulse puts it high, before any coil relay.
- **Left behind**: the last code, bit 13 low, both strobes high. A later capacitor pulse repeats the last coil relay's pulse to the side it is on. The stock the same.

**Could we have damaged them?** ?. The first reading of these two relays in any record was already all reflected (F), so there is no "before" to compare with. Whether the stock ever used them well on this radio: ?.

**Our relays move only in receive** (F, `rly_step(!tx)`, on the radio's image too): our tune never switched these contacts with power on them.

**Not mended**: the drive that ends early. It would leave a coil driven through a key-up, or hold the main loop longer inside a tune, and nothing shows yet that it helps. `--drive` below answers it: if relay 4 or 5 passes only while driven, this is the mend to make.

## 2. A check that needs no transmitting
In a development image only (`PMR171_DEV_PEEK=1`): message 0xDE, RELAY_TRY (`firmware/devpeek/relaytry.c`, `docs/protocol.md`), over the USB cable only.
- It holds any pattern of the 20 relays in receive. Every key-up is refused on every band while it holds and until the bypass is back ("tuner relays not known").
- It ends when asked, after 2 s without being asked for again, 60 s after its first pattern, and at a tune, a sweep or a transmission. Every end puts the bypass back.
- Drive: one coil relay's strobe left low as the stock leaves it, 2 s at most.
- The script: `~/.local/state/openpmr/coil-check/run.py PORT ...`. Its pass mark is at its top, written before any run. OPEN: 20 dB or more below what the relay should give. THROUGH: within 4 dB of it.
- **It may hear nothing**: whether receive passes the tuner is not known (`hardware-unknowns.md` row 80). The script uses the 4000 nH relay as its proof; when that doesn't take the signal down it says BLIND and nothing else.

## 3. Freeing a stuck contact
`--exercise 4,5 200`: in and out 200 times in receive, by the same 10 ms pulse as the stock's, at our tuner's pace (a relay a 20 ms, 30 ms to settle), then the check. Part and ratings: ? (`hardware-unknowns.md` rows 78 and 79). Assumed: a latching relay's life is far over 200 moves, and moving it with no power on it wears it least. It can clean a contact; it can't mend a burnt coil or a broken joint.

## Safety
Transmit protections: one more reason to refuse a key-up, in development images only. In every other image the tuner glue compiles to what it was: all of it is under `PMR171_DEV_PEEK`, but for one test in `apply()` that is a constant 0.

## Tests
`test_relaytry` 167 checks, 0 failed: the holds, all four ends, 50 times in and out counted at each relay, the drive's 2 s, no key-up while a pattern is in. It caught two faults of mine: an end asked for left the pattern in, and the first time in was skipped. `test_tuner_glue`, `test_tune_glue`, `test_keygate_glue`, `test_devpeek`, `test_scrread`: 0 failed. ARM syntax, development: 0 errors. The script on made-up radios: all pass. `test_usbctl` (guard, link, peek): 125 passed.
- Not run: a firmware build, the full suite, anything on a radio.

## Next
1. Step 4 is written: `own-tuner.md`, the part on own-tuner-2.
2. A development image of this branch, then `--check c`, `--check b`, `--drive`, and `--exercise 4,5 200` only when the check says OPEN.
3. Number 0xDE goes in `codes.md` for this branch.
