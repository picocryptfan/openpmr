# stock-cmp-a: the stock's transmit code against ours

Brief `stock-cmp`, areas A and A2 (the rest of transmit), 29 Dec 2026. Read only: no radio, no key-up, no build, no code changed. The stock is V3.7.2 (the radio's own backup), read routine by routine with `tools/stock-ana.sh`; ours is master `911b0d812`. `ts` = `0x2405d3a0`, `store` = `0x24017014`. A stock clock tick is 10 ms (480 samples at 48 kHz, `0x0805a298`). The wait at a keyed move (µs read as ms) is `sweep-fix`'s and is taken as known. Number 4 below was number 3 in the first version of this report.

## Mistakes, most harmful first
1. **The CW tail is shown in the wrong unit (high).** "TX to RX delay" is shown as 10 ms a step (`firmware/settings/settings.c:311`, factor 10, " ms"; manual 4 "0-500 ms", manual 7 "80 ms to start"). It runs at `value x 50 + 1` ticks (`cw_gen.c:491`), and a tick is 1/1500 s: the keyer's dit is 1800 ticks / WPM in the same timers. So a step is 33 ms, "80 ms" is 0.27 s, and "500 ms" is 1.67 s. The stock's tail is `value x 60 + 1` of the same ticks (`0x08037120`): 40 ms a step, 15 to start (id 89), 0.6 s.
   - User: the radio stays in transmit over three times as long as the setting says. Smallest mend: count 60 a step as the stock does and show 40 ms a step (0 to 2000 ms), in `settings.c`, `web/settings-table.js`, the two manual lines and their tests. The default is the owner's choice: 8 stays near today's (0.32 s), 15 is the stock's. CAT carries the bare number, 0 to 50 (`pmr171_cat_glue.c:921`), so only its meaning changes. How the stock's own menu names the step: not known.
2. **The stock's SWR trip can be much faster than the 1.5 s we took it for (count high, real time not known).** The main loop's gate `0x08059c44` is only closed after the eighth pass of its state counter (`0x24033ffb`, rewound at `0x0805a0c4`), and every pass takes a sample (`0x08059b48` to `0x08046638`). So there are up to 8 samples in a 10 ms tick, not one. 25 results of 6 passes are 150 passes: 0.19 s at the fastest, 1.5 s only if a pass took 10 ms. `protect-trace-3.md` section 1 is wrong there, and our 1250 ms (`txprotect.c`, the PMR-171 row) rests on it.
   - User: just over the threshold ours holds the carrier up to 1.25 s. At SWR 8.5 and up ours trips in 4 results, about 0.2 s. Mend: none before a reading. Time `0x24016f82` (it counts 0 to 25) on a stock key-up over the threshold; then set the time. An outside tuner needs its search time, so shorter is not simply better.
3. **A paddle touched and let go in the gap between two elements is lost (high for the code; how often it bites not known).** The stock reads both paddles on every pass of the gap (`0x08037794`; V3.7.7 too, `0x080376fc`). Ours reads them only on the gap's last pass (`cw_gen.c:1148`, `CW_PAUSE`). The gap is 54 ms at 20 WPM and 94 ms at 12. Upstream UHSDR made that change in 2019 (`89ed5057a`) to mend the word spaces.
   - User: a quick dit or dah goes missing; in iambic A most, since it doesn't read the paddles during the element either (B does). Mend: call `CwGen_CheckPaddleState()` on each pass of the gap, keep the word-space code, and add a test with a tap inside the gap. In iambic A a squeeze let go in the gap then sends one more element, as on the stock, so somebody who keys should try it.
4. **The stock's trim of the transmit I/Q balance is left out (high that it is in the stock; its effect not known).** After each transmit frequency set, `0x080349e0` sets the I and Q gains of the translated path (`ts+0x34`) to 1 + v and 1 - v, v = id 583 x 5 / 2731 (`store+0x2dc`, the CAT 0x64 value, -128 to 128; -128 is no trim, and so is 128: the call at `0x08047310` takes the low byte alone, signed). Ours never reads id 583. `cat-cal-fields.md` has its role as not traced: this is it.
   - User: at most a stronger image 24 kHz away, which the 45 MHz filter should cut; not measured. The value in this radio is not known (our saved copy doesn't give that id). Mend: read id 583 with the other transmit calibration and put it in `ts.tx_adj_gain_var` for the translated path. Small. Worth a look by whoever works on stray signals.
5. **The V/UHF drive factor is one radio's readings, not the stock's rule (high for the code; what it does to the watts not known).** `eepromcal_vup_factor` (`firmware/eepromcal/eepromcal.c:857`) holds a table read off one radio. The stock works it out: id 486 (2 m) or 487 (the other V/UHF bands) / 100, x `ts+0x5d6` / 100 (always 100), x the power step / 20 (range 0) or / 10 (range 1), 0.55 at most. The rule is in `vu-trace.md` already. Both ids default to 100 (V3.7.7: 45).
   - User: on another PMR-171 the V/UHF drive is worked out from the wrong radio's figures. FM made by the chip climbs to a watt target of its own, so it may not show there. Mend: read ids 486 and 487 with the other transmit calibration and use the rule in place of the table, with a test on both ranges.
6. **Reports and comments that are wrong (high), no harm to users.**
   - `pa-safety.md` and `stock-meter.md` put the switch of the stock's HF watt cut at `ts+0x1af`. It is `store+0x1af`, id 38, on by default: a stock radio on the 20 W range does cut back above 30 W (12 W on band index 10).
   - `pmr171_meters_glue.c:265` says the SWR trim's gate `ts+0x143` isn't traced. It is 1 with a tuner match in, 2 when none was found, 0 with the tuner out (`0x0805cf36`, `0x0805d29c`). Ours already trims only when matched, so the code is right.
   - `docs/stock-firmware.md` (the VOX_EN row) and `settings-trace-5.md:19` have the stock's VOX letting go after 0.5 s. It is looked at once a second (`0x08059d30`), so it keys up to 1 s late and lets go 1 to 2 s after the sound.
   - `docs/stock-firmware.md` (the TOT-TIMER row) leaves out that the stock's timer stands still while a menu or app screen is open (`ts+0x5d`, `0x080578f4`).
   - `tx_processor.c:818` says the sub-tone gives about 300 Hz. By calculation it is 173 Hz in narrow and 691 Hz in wide, the same as the stock's.

## The PTT output on the ACC socket
- **No pin or expander bit of its own was found in the stock.** What moves with transmit in its key-up and unkey: PB1 (HF) or PA9 (V/UHF), expander 6 bits 0-3 with the strobe on expander 5 bit 14, expander 1 bits 8-10 (the sound source), expander 2 bits 3-4 (the V/UHF side), expander 0 bit 3 (speaker amplifier), PB12 and PB9 (the red and green LED), and the DACs. **Ours drives every one of these**, in the same order. No plain text about a PTT output is in the image either, and no setting for one was found.
- So the socket's line is most likely taken in hardware from PB1/PA9 or from the relay code. Bit 0 of that code is 1 in both transmit codes (5, 7) and 0 in both receive codes (6, 4). Then it works in ours already, and manual 11 ("OpenPMR doesn't drive it yet") and `function-record.md` say more than anybody checked. Which line it is: not known. My search covers pins and bits written with fixed numbers; one written through a table could be missed (medium).
- **Order against the RF, in the stock:** relay code, 11 ms, PB1 or PA9, the Si5351 (100 µs), the BK4819's carrier (150 µs), the codec, then the DACs: only then RF. Voice is muted 40 ms more, CW isn't. After PB1 no wait is in ms, so an amplifier relay on PB1 gets a few bus writes of lead (time not measured), and one on the relay code 11 ms more. At unkey the DACs go to 0 first, PB1 or PA9 low after the codec, then the relay code: RF is off before the line drops. **Ours is the same, with 150 ms more lead at key-up** (200 ms in FM by the chip) from the wait in the wrong unit. When `key-up-wait` cuts that to µs, an amplifier loses the lead. That job should know it, and an "amplifier delay" setting (0 by default) would belong there.
- **What settles it:** a meter on the ACC socket's PTT pin against ground, in receive and through one short key-up at the lowest power on ours, then on the stock (HF, and V/UHF if wanted). It needs a key-up, so the owner's OK; Aram has the bench for it. Without a key-up: radio off, a continuity check from that pin back to the board. **Size of the mend:** the same reading on both: two lines of text (manual 11, the function record). Ours silent where the stock moves: one field in the board's row in `txswitch.c`, a write before PB1 and one after it, as the speaker amplifier has, and a test.

## What to learn from the stock
- It works out the drive again for the dial's band after every SWR result while keyed (`0x08046070`, called from `0x080468ae`), so a missed change heals itself. Ours does it only when something asks: a dial move, a power change, a supply reading. No missed case was looked for.
- TUNE and the SWR sweep leave out the power step and run at the band's full drive (`0x08045d0c`); id 313 picks TUNE's range. Not compared with ours.
- A straight key's tone lasts at least to the next 10 ms tick (`0x080379e2`), which hides a bouncing contact. Ours ends with the line, and no debounce of the key's line was found.
- Its VOX holds through pauses of 1 to 2 s; ours lets go after 0.5 s.
- It samples forward and reflected on every pass of the loop, so its meter and trip are as quick as the loop. CW starts with no mute at key-up (`0x0804774c`).

## Table
Files: rm = `uhsdr/mchf-eclipse/drivers/ui/radio_management.c`, sw = `firmware/txswitch/txswitch.c`, tc = `firmware/txcarrier/txcarrier.c`, tp = `firmware/txprotect/txprotect.c`, cw = `drivers/audio/cw/cw_gen.c`.

| Item | Ours | Stock | Verdict |
|---|---|---|---|
| Order of the switch, DACs to 0 first; PB1 / PA9; expander 1 bits 8-10 by source | rm:1726, sw `txsw_key_path_x`, `exp1_src` | `0x080473e8`, `0x0806d1a0`, `0x0806d524` | same |
| Relay code, strobe, 11 ms; held low on HF in CW | sw `txsw_key_path_x` | `0x0805cc00` | same; TUNE too, its flag is set after the key-up (`0x08050d86`) |
| PA9 at the mic press on HF | sw, `hf_vu_pin` 0 | `0x0809529c` | different on purpose (V3.7.7's way) |
| BK4819 transmit-on: registers, values, order | tc `txc_key` | `0x0805f4ec` | same (0x36 written each time, the stock only on a change) |
| Its wait at key-up | `txcarrier.h`, 150 / 200 ms | 150 µs | mistake, known (brief `key-up-wait`) |
| BK4819 receive-on; expander 0 bit 2, 7 bits 15, 11, 12 | tc `txc_unkey`, `txc_key` | `0x0805f5e8`, `0x0806cd60`, `0x080473ac` | same |
| FM by the chip from | sw `fm_hi_hz`, 30 MHz | 17 MHz (V3.7.7: 28) | different on purpose (#15) |
| Filters: before the carrier, or after it | rm, `bpf_keyup_refused` | `0x080472fe` | different on purpose (bandpath-fix) |
| I/Q trim, id 583 | none | `0x080349e0` | mistake 4 |
| FM chip power loop: start | `TXC_FMPL_START` 10 | 100, `0x08048558` | different on purpose (txc-fm-digi-2) |
| SWR trip: 25 results; the time | tp, 25 / 1250 ms | `0x080469de` | mistake 2 |
| SWR trip: after it | unkeys | `0x080469ee`: DACs 0 and PB1 low, stays in transmit | different on purpose (tx-protect) |
| SWR threshold to start | 3, never off | 1 = off, id 426 | different on purpose (`txprotect.h:52`) |
| Heat 70 / 64 °C | tp row; unkeys | `0x080567b8`; a message only | different on purpose (tx-protect), the figures the same |
| Supply 5.50 V, 17.5 and 18.0 V; SWR trim only with a match in | tp row, `pmr171_meters_glue.c:266` | `0x08056912` (unit 0.1 mV proven), `0x08046866` | same |
| HF over-watts | trips at its limit | cuts the drive above 30 W, `0x080483c0` | different on purpose (pa-safety) |
| CW tail | cw:491 | `0x08037120` | mistake 1 |
| PTT let go to unkey, 30 ms; voice mute at key-up, 40 ms | rm:2804 and the end of the switch | `0x08047920`, `0x08047750` | same |
| Mute at key-up in CW | 10 ms (id 297, to 250); what is keyed in it goes out whole | none | different on purpose (cw-key-memory) |
| Keyer: states, elements, space, weight, ultimate, ranges, Morse table; key and paddle lines, reversed | cw:475 on, `Board_PttDahLinePressed` | `0x08037360` to `0x08037a7c` | same |
| Paddles read in the gap | cw:1148 | `0x08037794` | mistake 3 |
| CAT transmit on and off | `pmr171_cat_glue.c:712` | `0x08094308`, `0x08094370` | same |
| CAT transmit on in CW | held until the off | one blip, ends after the tail | different on purpose (`test_cwkeep`) |
| Microphone gain and boost, ALC, compressor table, EQ shelves, filters, Hilbert pair, level per mode, pre-emphasis, sub-tone | `tx_processor.c`, `audio_management.c` | `0x080395d4` to `0x08039c50`, `0x08034adc` | same (filters to 1e-6) |
| Limiters, AM linearising, more EQ bands, own compressor, tone burst in wide | `tx_processor.c` | none; counts the burst's doubling twice | different on purpose (fm-voice-width, am-bench) |
| Codec's wait, 10 ms, microphone only | `Codec_PrepareTx` | `0x080361c2` | same |
| VOX | `vox.h`, 60 ms and 500 ms | `0x0806bff4` | different on purpose (`stock-firmware.md`, VOX_EN) |
| TX timer | tp:519, in ms, always | `0x080578f4`, once a second; HF only at range 0 | different on purpose (`stock-firmware.md`, TOT-TIMER) |
| HF drive table and cap 0.55; the DACs' formulas and ramp, HF and V/UHF | `eepromcal_hfp_factor`, sw:335, sw:508, sw:526 | `0x08045978`, `0x08045f54`, `0x08045590` | same, but for our 25 and 30 W steps |
| V/UHF drive factor | `eepromcal_vup_factor` | ids 486, 487 | mistake 5 |
| V/UHF chip level | climbs to a watt target | the radio's own stored level | different on purpose (vu-drive) |
| Drive worked out again after a reading | when something asks | `0x08046070`, each time | not known if a case is missed |

V3.7.6 has the same constants in all of A2's routines. V3.7.7 has too, but for the line inputs, gone from transmit, and what `stock-377.md` lists. DMR: the stock's module makes the signal and ours has no DMR transmit, so there is nothing to compare.

## Not known, and next
- Not known: the tone burst's length (`ts+0x238`); what `ts+0x146` stops; whether 173 Hz of sub-tone opens every repeater in narrow; how our supply and heat times stand to the stock's 2.6 s a result; the choice of sound source line by line; what the ACC socket's PTT pin is wired to.
- Next: mends 1 and 3 (both touch `cw_gen.c`), then 5, then the text of 6. 2 waits for a timed reading and 4 for whoever has the stray signals.
