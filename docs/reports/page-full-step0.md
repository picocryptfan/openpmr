# What the messages let on can make the radio send (read in the firmware, 29 Dec 2026)
**No change starts a sending by itself; most can free one that was left on.** So from `bf91341c5` a change goes to the radio only while nothing is left on (`Hub::in_way`: the five rows, a schedule, a sequence, automatic replies, anything sent), and until the radio has told its rows. Files: `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_*_glue.c`.

| Message | What it reaches | Proof |
|---|---|---|
| All reads, SUBSCRIBE | nothing that keys | `on_msg`, `oproto` |
| STATE_SET; what else moves the radio: VFO_CTL, SCAN_CTL, SAT_CTL, CHAN_SET on the channel in use (`Pmr171ChanUi_ChanTouched`) | a waiting APRS beacon: FM or a quiet channel frees it | `aprs` 434 and `env_busy` 125 |
| FT8_STATION, SET_TEXT of the call sign | the same beacon, which waits for a call sign | `aprs`, `env_call` 140 |
| FT8_CLOCK; JS8_CTL's offset | moves the slot an armed WSPR, FT8 or JS8 sending waits for | `wspr`, `Pmr171WsprTx_Tick`; `js8` 850 |
| JS8_CTL (0x9D), FT8_CTL | JS8's automatic replies, if on. Only a link in control turns them on, and they go off when it loses control (`auto_link`). JS8_SEND is refused here, so the page can't. One gap: HELLO and CONTROL taken in one pass of the main loop would keep them; the radio tells JS8_TX at CONTROL, so the hub sees them | `js8` 766, 832 |
| The row Mode (0x1031) | as STATE_SET and JS8_CTL together; and VOX, which acts by mode | `modekey` 497; `vox` 79 |
| TX lock, TX range, Watt protection, squelch, TX audio from, VOX level, Beacon mode | free or feed a beacon or VOX that is on; nothing else | `aprs`, `vox` 170, `cwtext` `bc_start` |
| RS-232 CAT | its program may key: may be turned off, not on. New | `pmr171_cat_glue.c`, `rs232_byte` |
| The five rows of `STARTS_TX` | may be turned off, not on | `near_rule` |
| Action rows | only Save point, Import channels, Clear channel sets run from a link; none keys | `mw_action_step` |
| MEM_SET, LOG_ADD, TIME_SET, SAT_SET, SAT_CLEAR, TUNER_MEM_CLEAR | their handlers ask for no key-up; what they call was not followed further. Held back like the rest | `on_msg` |
| RESTART | an APRS beacon left on goes on after it | `aprs`, `bcn_boot` |

- **Not seen by the hub:** A-CALL between two calls, and a voice clip that repeats. Started by hand at the radio, they go on whatever the page does. A change of mode or band ends an A-CALL run, but one inside the band moves its next call; any move ends the clip (`acall` 381, `keyer` 376).
- **A key or a paddle held down** at the radio was not traced: whether a change to CW then sends is not known.
- **`hub::remote_rule`'s list:** STATE_SET and FM squelch can free a beacon too, but `in_the_way` refuses both to a paired device in just those cases. Nothing to mend.
- **Dashboard's own Radio page on the cable** tunes with no such check, like the app's own window: tuning to FM there freed an APRS beacon left on. Held back since `page-mend` (`page-full.md`, Mended).

## Tests
- On `bf91341c5`: the connector 2 passed, the link 218 passed, 0 failed. `run.py`, the cases `page_minds` (new: every change against each of the five rows and each armed message), `page_whole` and `page_rules`: 20, 17 and 19 right, 0 failed.
- On `e599f8f70`: the four broken copies of the guards were each noticed; web tests 275, 292 and 503 right, the layout check 320 of 320, `webview.py` 22 right. All of `run.py`: 290 right, 7 failed, every one a sending that ended after its second and not as the program died. The fault was the simulated radio's: it knew the programs at its port by the port's name, and a sandbox beside it had a terminal of the same name, so it never saw the port let go. Staged with such a sandbox, the same seven rows failed; it now asks for the same device, and they pass (`page-full.md`, Mended). Nothing in the connector held the port.
- Not tried: Dashboard, a radio. No FM beacon was freed on a radio: the table is from reading.

## Next
1. The page is built (`page-full.md`). A refusal comes as ERROR 7 with the details 0xE4 to 0xEC; `link.js` has the words for a page that is near (`near` in `refusal`).
