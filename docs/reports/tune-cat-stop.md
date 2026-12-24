# tune-cat-stop: a program's PTT off ends a tune, and the SWR sweep reads

24 Dec 2026. Branch `tune-cat-stop` from `f2f74356c`. From @aramder's bench notes (#407). Built and tested on a computer; no radio.

## 1. A PTT off from a program ends a carrier

What each path did before, with a tune, the sweep or TUNE running (`test_tuneoff`, 276 of 716 checks failing on the base):

| Path | Before |
|---|---|
| Stock CAT PTT off (`glue_set_ptt`), FT-817 0x88 (`CatDriver_CatEnableTX`), an 88 in a packet the full USB ring dropped (`usb_dropped`) | asked for TX off, which the PTT handler doesn't look at while `ts.tune` is set; between key-ups it was used up in receive. The tune went on and keyed again |
| RTS dropping | nothing, unless RTS had a key-up of its own |
| The app's PTT off (open protocol) | nothing: `opctl` had no key-up to let go of |

Now one flag in `pmr171_pttstop_glue.c` (`Pmr171PttStop_ProgramOff`), set by `RadioManagement_Request_TxOffCmd`, by RTS dropping and by the app's PTT off, only when a carrier runs or is due. It stands until that carrier has ended, so one that lands in the USB interrupt or in the middle of a pass isn't lost. The tuner's tick takes it as a TUNE press ("Tune stopped"), the sweep's as MENU, and TUNE ends in the stop's own tick. The tuner and the sweep look once more just before a key-up. A tune asked for and not begun, and an auto tune due at the unkey, go too.

With no carrier it changes nothing, now or later. PTT off then on over a tune: the tune ends and the program is on the air.

Programs that send PTT off by themselves:

- Hamlib (`ed834ba85`): none at open, at close or while polling, in the PMR-171 and FT-817 drivers. It sends one after a PTT on that the radio refused (`rigs/guohetec/pmr171.c:788`), and on a band change while it holds PTT (`src/rig.c:2742`).
- JS8Call (`TransceiverBase.cpp:150`, `shutdown`): PTT off at each disconnect. It ends an operator's tune. The manual says so. WSJT-X's own source isn't on this computer: not known.

## Tests

`test_tuneoff` (new): the three glue files whole with the program's paths and the PTT handler cut from the fork's text; 11 moments by 8 paths, 3 s after each, the user's mode, dial and tune level back, and the next tune still starts.

## Next

Part 2: the sweep's power rule in `firmware/swrsweep`, its tests, the glue, the texts, the manual.
