# cat-cal-fields: which field each stock calibration id (CAT 0x55-0x64) holds (static)

Independent static RE of a stock image (UHSDR ForQ900-H7-V6-171, **V3.7.6**), contributed from outside the project. No device run for this report; described in words, no stock listings. Addresses are running addresses of that V3.7.6 image (written at `0x08020000`; `ts` = `0x2403e784`) and do not map to the SWD backup (V3.7.2). What carries over is the wire behaviour and the field each id names: the opcode-to-id map and the 0x60/0x61 offset match `bw-cat-trace.md` § 4, and id 1 lands on the same `ts+0x16d` / `+0x17f` there, so the settings layout matches. Confidence: static, V3.7.6: read in the code, not checked on a radio, except where id 6 says so.

## The ids

`bw-cat-trace.md` § 4 has ids 2-10 as "per-band or per-mode words (unknown)". The getter (`0x08049604`) and setter (`0x08049804`) switch on the id; read by id:

| Id | Cmd | Field | Setter clamp | Already in our docs as |
|---|---|---|---|---|
| 2 | 0x58 | per-band forward meter trim, store `+0x264` + 2 x band | - | setup-trace rows 499-531 |
| 3 | 0x60 | `+0x5dc` | -1499..1499 | setup-trace id 546; BK4819 frequency calibration (hardware-reference) |
| 4 | 0x59 | per-band reflected coupling byte of the SWR meter | - | the meter's coupling |
| 5 | 0x62 | `ts.dbm_constant` | -100..100 | DBM_CALIBRATE 379 (calib-format) |
| 6 | 0x63 | `ts.voltmeter_calibrate` | 0..200 | VOLTMETER 178 (calib-format) |
| 7 | 0x61 | `ts.freq_cal` | -1499..1499 | FREQ_CAL 75 (calib-format) |
| 9 | 0x57 | store `+0x2b9` + band | - | setup-trace rows 547-562 |
| 8 | 0x55 | store `+0x2a8` or `+0x2ca`, chosen by mode | - | not traced further |
| 10 | 0x64 | variant A (`ts+0x5cf`) above 2: hf-power's table A (store `+0x404`), row = band, column = power step - 1 (store `+0x2e2`); the new cell is sent at once, as the cell value x 0.5 dB, to a serial step attenuator on PF0 data, PF1 clock, PF2 latch (meaning inferred). Variant A 0-2: store `+0x2dc` (s16), the trim of the transmit I/Q balance, taken as a signed byte: -128 and 128 are both no trim (`stock-cmp-a.md`, mistake 4) | A above 2: 0..64; else -128..128 | hf-power (table A, role not stated); pin-map PF0-PF2 |

## Why ids 5, 6 and 7 are those fields

- **Id 7.** The setter stores the value, then calls the third entry of the oscillator object (UHSDR's `init`, `isPresent`, `setPPM`) with the value / 10.0: UHSDR's frequency calibration menu, `osc->setPPM(ts.freq_cal / 10.0)`. A setup menu item also steps the same word by one, clamps it to ±1499 and resets it to 0, which are `MIN_FREQ_CAL`, `MAX_FREQ_CAL` and the default.
- **Id 5.** The receive dBm routine takes the word, subtracts 225, and 3 more when the FFT length is 1024: UHSDR's `ts.dbm_constant - 225 - (sd.fft_iq_len == 1024 ? 3 : 0)` in `ui_spectrum.c`.
- **Id 6.** The supply-voltage routine scales the ADC reading by the word + 900, UHSDR's voltmeter formula (`ui_driver.c`). On one unit (the contributor's), a value set with 0x63 changed the voltage shown.

## Wire details the current dispatcher gets wrong

- **0x62 has the offset too.** The shared handler subtracts 100 from d1 before the setter for 0x62, and the getter adds 100 for id 5, so 0x62 reads and writes value + 100, like 0x60 and 0x61. `cat_cal_offset` had 0 for it.
- **A set replies with the byte sent.** After the setter, both handlers put d1 back in the reply, not the stored value. When the setter clamps, the reply still shows what was sent.

## What changes in ours

- `cat_cal_offset`: 0x62 joins 0x60 and 0x61 (100).
- The dispatcher's set reply is the sent byte (`test_cat.c` checks it with a hook that clamps).
- `pmr171_cat_glue.c`: ids 5, 6 and 7 read and set the SET page's System rows (dBm calibration, Voltmeter cal., Freq. calibration) through `Pmr171UiApps_RowGet` / `_RowSetLink` (a refusal leaves the Settings page's message as it was). Those rows already clamp as the stock (±100, 0-200, ±1499), and Freq. calibration is a TX row, so a set is refused in TX. Ours stores and saves it but applies it to no frequency yet: `Pmr171Osc_SetPPM` does nothing, as the Si5351 is never retuned. Until now 0x61-0x63 changed only a RAM array that nothing used, so this is new for a program that already sends them.
- A value set over CAT lasts until power-off and is never saved, as 0x56's (`cat-cal-ram.md`). These fields are in the stored settings, so they go through the same `cal_hold`, which now takes 32-bit cells too: the save and the settings hash see the value from before CAT's. The user's own change on the Settings page or in the menu, a settings load and "load defaults" end the hold, and that value saves. The stock differs: its setter only stores in RAM; on the contributor's unit (V3.7.6) a value set with 0x63 survived a power-off by the power key (whose path saves the whole settings, read in the code) and was lost after a hard power cut.
- One byte can't carry every frequency calibration. Ids 5 and 7 reach -100..155 on the wire, as on the stock, but Freq. calibration goes from -1499 to 1499. A radio set to 300 reads back as 155, so a program that reads the value and writes it back changes 30 ppm to 15.5 ppm until power-off. The reply doesn't show it.
- Voltmeter cal. scales the battery reading by up to 10 % either way (0-200 around 100). A value set with 0x63, which is taken while transmitting too, changes the voltage shown and sent to programs. The TX protection's supply check, the last key-up's supply record and the firmware update's battery check take the saved calibration (`Pmr171Meters_Supply10mv`), so a program can't move them. The Settings row still does, as before.
- Ids 2, 3, 4, 8, 9 and 10 stay in the RAM array: their fields are stock-only or not traced, and writing the meter or BK4819 calibration from the link is left for a separate change.
