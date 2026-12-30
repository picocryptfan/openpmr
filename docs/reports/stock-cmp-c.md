# stock-cmp-c: the radio's body, the stock's code against ours

Job `stock-cmp`, area C, 29 Dec 2026 (UTC), on master `1761f4541`. Reading only: no radio, no build, no code changed. The stock is V3.7.2 from the SWD backup (`tools/stock-ana.sh`), each routine named here read again from its instructions, not from our reports. Our own words, no copied code. `ts` = `0x2405d3a0`, config = `0x24017014`.

Two units, proven from the code. `0x080203b4(n)` waits n milliseconds (it polls the HAL tick). The routine `0x0805a294` runs once per audio block: it adds 32 samples a call and steps the clock `ts+0x1e8` at 480 samples, so at 48 kHz a call is 2/3 ms and a clock step 10 ms.

## Mistakes, most harmful first

1. **"Low voltage cutoff" does nothing in our firmware.** The stock (`0x08056728`): with the row on and the average supply under the level, it saves and switches the radio off after 60 s in receive (6000 clock steps of 10 ms); transmitting, or a reading back over the level, starts the 60 s again. Ours: UHSDR's handler that did the same is left out of our build (`uhsdr/mchf-eclipse/drivers/ui/ui_driver.c:5884`, `#ifndef PMR171_BOARD`), and the only other reader of the setting is the firmware update's battery rule (`pmr171_fwupdate_glue.c:154`).
   - A user notices: nothing, until the pack is run down. They were told otherwise: the manual says the row switches the radio off (`docs/manual/11-sockets-power-battery.md:38`; chapter 6 line 75 counts on it too).
   - How sure: high (every use of the setting searched, both sides read). `docs/reports/battery-colour.md` noted it on the way; it is in no list of known issues that I found.
   - Smallest mend: where the supply result comes in, count 60 s of receive with `meters_low_battery()` true and then ask for the power-off that CAT 0x0C uses (`UiDriver_PowerOffRequest`). A key-up or a good reading starts the count again; an unknown supply (0) never counts. Until it is in, correct the two manual lines.
2. **A long press takes 1.5 s on ours and 1.0 s on the stock: a tick read as a millisecond.** The stock's key task (`0x08051ba4`) calls a press at 200 counts and a long press at 1500. `0x0805a294` adds the counts, one per audio block, so they are 0.13 s and 1.0 s. We took one count as 1 ms (`docs/reports/keys.md`, marked a guess) and set 1500 ms (`firmware/keys/keys.c:4`).
   - A user notices: every hold needs half a second more than on the stock, and letting go between 1.0 and 1.5 s gives the short action instead.
   - How sure: high; the stock's audio stream runs at 48 kHz (`docs/hardware-reference.md`, Audio and IQ stream). The maker's manual says about 2 s, which fits neither.
   - Smallest mend: 1000 in place of 1500. The feel of a key is the owner's choice: ask first.
3. **Our copy of the stock's tuner search starts on a relay pattern the stock's search never uses.** The stock's tune searches one pattern only: relays 2 and 3 in, 0 and 1 out (`0x0805d1dc` case 3; `0x0805d5f4` has one caller, which always passes 0). Ours tries relay 3 alone first, then the stock's (`firmware/tuner/tuner.c`, the layout's `side[]` 0x8, 0xC). The stock uses 0x8 and "none in" only for stepping the relays by hand (`0x0805d3b0`).
   - A user notices: up to 16 of the search's 32 sets, each with its own key-up, go to a network the stock never chose. Whether 0x8 can match an antenna is not known.
   - How sure: high for the stock's pattern. It does not explain by itself why no antenna has matched: our search goes on to 0xC when 0x8 finds nothing.
   - Smallest mend: 0xC first in `side[]` (stored matches keep the side's index, so they need care), or 0xC alone in the stock search.

## What to learn from the stock

- **Its green T and its SWR after a tune prove little.** On the first two band numbers (160 and 80 m by our list; the numbering not checked again), the first capacitor that doesn't help ends the search: the set is stored, T goes green, and a correction (limit over SWR) is written that makes the meter read the limit. On the other bands the same happens when the SWR before the search was 8.0 or less and the last set reads under 1.1 times it; at 1.1 times or more it stores the bypass the same way. So a stock radio can show "tuned, 3.0" over a much worse match. Don't take its screen as proof that an antenna can be matched.
- **How the stock searches** (corrects the tuner line of `docs/stock-firmware.md`): eight inductors, one at a time, each read twice with the first reading thrown away; then eight passes over the capacitors, the first with the smallest alone, each later pass starting one size larger and going down. That is 8 + 36 = 44 sets, the "about 44" that `docs/reports/tuner-stock-search.md` could not explain. A capacitor stays when it reads no worse than the best so far plus 5 %. Never more than one inductor. Our stock search equals its last pass, without the early exits; nothing found says to copy more. Our long search can combine inductors, which the stock never does.
- **The 0.1 gate** left open in `docs/reports/tuner-stock-read.md` is forward power: `0x24036730` is forward in watts after the band's correction, and with 0.1 W or less the stock does not search.
- **Throwing away the first reading after a relay moves** is cheap. Whether ours needs it is for the radio to say: ours keys again for every set.

## Table

| Item | Ours | The stock's | Verdict |
|---|---|---|---|
| Relay codes, groups, polarity, bypass set | `tuner.c` `rly_pmr171`, layout 0x0B | `0x0805cd58`, `0x0805d1dc` case 0 | same |
| Pulse, relays 0-3 and 12-19 | `expander.c` `seq_pulse`: strobe low 10 ms | `0x0805cc00`, `0x0805cc70`: 10 ms | same |
| Pulse, relays 4-11 | strobe back high after 10 ms | `0x0805cbb4`: strobe left low until the next pulse of 12-19 | different on purpose (relay-rest: no coil left driven) |
| Gap after each pulse | our planner's next step; gap not read | `0x0805ccb8`: 10 ms more | not known |
| Relays moved | only unkeyed, a key-up per set | under power, one key-up | different on purpose (tune-power) |
| Wait before a reading | 30 ms, then 20 ms of readings | `0x0805cf90`: 30 ms, then 20 readings of each input in a row | same wait |
| Reflected less 10 % of forward, else 5 % | `meters.c:130` | `0x0805cf90` | same |
| Forward below which SWR is not used | 0.25 W | 0.05 W reads as SWR 10; no search at 0.1 W or less | different on purpose (tuner.h) |
| Search pattern of relays 0-3 | 0x8, then 0xC | 0xC only | mistake 3 |
| Match limit | VSWR-TUNER + 5 %, under the SWR trip | VSWR-TUNER + 5 % | different on purpose (reviews of #38, #68) |
| Failed tune | bypassed, no correction | stores the set or the bypass and corrects the meter | different on purpose (tuner-stock-search) |
| Matches kept | 24, saved, by part of a band | one a band, in RAM, recalled only by TUNE | different on purpose (tuner-memory) |
| Power-off allowed | receive only | `0x08056348`: receive only | same |
| Power-off, first part | mute, message, tune ended, save, 0.3 s | `0x0805624c`: mute, message, save, speaker off, 1 s | different on purpose (parity-fix) |
| Power-off, passes before the cut | 31 | `0x0806d350`: 31 | same |
| The cut | `uhsdr_board.c` `Board_Powerdown`: expanders, interrupts off, clock reset, LED, backlight, PC13 last | `0x0806d304`: the same, expanders after the clock reset | different on purpose (comment in the code) |
| POWER hold | 3 s | the key task's long press, 1.0 s by mistake 2's count (path medium, power-trace) | different on purpose (`power_key.h`, the maker's manual) |
| GPS time put in the clock at power-off | not looked for | `0x0805624c`, with a fix | not known |
| Low supply switches off | nothing | `0x08056728`: 60 s in receive | mistake 1 |
| Supply sum and pace | `meters.c:48`: 32 readings, one per 80 ms | `0x08056728`: the same sum, 32 readings, paced at 8 clock steps | same |
| PA temperature pace | the same 32 | `0x08056728` | same |
| Fan on | at the set temperature (`lights.h`) | `0x0806d6b8`: above it | different by 1 °C, not decided anywhere I found; harmless |
| Fan off, levels | 2 °C under; (t - 30) / 10, full from 70 °C | the same | same |
| Fan with config byte 0 at 6 | no counterpart | `0x0806d6b8`: runs full, never off; what 6 means is not known | not known |
| Shortest press | 20 ms | 0.13 s | different on purpose (keys.md) |
| Long press | 1.5 s | 1.0 s | mistake 2 |
| Repeat while held | about 5 a second, some keys | none in `0x08051ba4` | different on purpose (`keys.c:4`) |

Counts: same 9, different on purpose 11, mistake 3, not known 3, and one harmless difference nobody decided (the fan's 1 °C).

## Docs this makes out of date (not changed here)

- `docs/stock-firmware.md`, tuner line: the search's order and early ends. `docs/reports/keys.md`: the tick guess.
- `docs/hardware-reference.md`, exp 6: "held while the tuner state is 2, unless a setting is 1" should say held in CW, except in a tune (`0x0805cc00` tests `ts+0x142` for 1 and the mode `ts+0xb3` for 2).
- The two manual lines of mistake 1.

## Next (not reached)

1. The meters' display and its pace: `docs/reports/stock-meter.md` covers the figures, not read again here.
2. Key light and screen start. The sleep and wake routine is `0x0806d374` (its two writes of `ts+0x5d7`), the panel start is in `docs/reports/power-trace.md` § 2.
3. Sounds: the key click's length and pitch. Counters stepped per audio block, their purpose not read: `ts+0x224`, `+0x248`, `+0x124`, `+0x14e`, `+0x162`. Ours clicks for 20 ms at 1000 Hz.
4. The knob: `0x0805ea84` against ours. The clock chip: the stock's set-up is `0x0806df6c`; ours not read against it.
5. What calls `0x0805d3b0` (relays stepped by hand), and what config byte 0 is.
6. V3.7.6 and V3.7.7 where they differ.
