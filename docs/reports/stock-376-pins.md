# stock-376-pins: PF0-PF2 drive a step attenuator, PA8/PA15/PI11 a second BK4819 (static)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. Before 23 Dec 2026 this report gave them 0x20000 lower (file offset + `0x08000000`); RAM addresses were right.

Independent static RE of a stock image (UHSDR ForQ900-H7-V6-171, **V3.7.6**), contributed from outside the project. No device run; described in words, no stock listings. Addresses are from that V3.7.6 image (`ts` = `0x2403e784`, store = `0x24018628`) and do not map to the SWD backup. What carries over is the pins, the bit order on them and the register numbers written. Confidence: static, V3.7.6: read in the code, not checked on a radio; every meaning below is inferred. All six pins stay on pin-map's TX-side list: nothing here is a reason for ours to drive them.

## 1. PF0, PF1, PF2: a serial step attenuator (pin-map "guess", hardware-unknowns row 35)

- The bus (read in the code). One routine (`0x0805d210`) sends one 8-bit word: PF2 and PF1 low, then 8 bits least significant first, each bit put on PF0 and clocked by a PF1 high pulse, then a PF2 high pulse. So PF0 is data, PF1 clock, PF2 latch. There are short busy-wait delays between the steps.
- The word (read in the code). The value sent is the wanted attenuation in dB x 4: 0.25 dB per count. The setter (`0x0805d2ac`) clamps the request to 0-31.5 dB before it sends. That word shape (7 bits of 0.25 dB, latched by an enable line) fits a serial digital step attenuator; the part is not identified (no marking read).
- Start-up (read in the code): every board is sent 0.5 dB once, unconditionally (`0x0806f358`, through a set-up routine that also records a type byte; the step and maximum it derives from that type, 0.5/31.5 or 1.0/30.0, are read by nothing else).
- In use (read in the code): the frequency set (`0x0804780c`) re-sends it only in receive (`ts+0xaf` 0) and only on variant A (`ts+0x5cf`) above 2. The value is hf-power's table A byte for the current band and power step: row `ts+0xab` (the band index of `setup-trace-3`, which this routine sets from the frequency just before), column the power step - 1 of the current range (`ts+0x128` picks store `+0x2de` or `+0x2df`; the column is kept at store `+0x2e2`), x 0.5 dB. It is sent only when the byte differs from the last one sent.
- CAT 0x64 (cal id 10, read in the code): on variant A above 2 it writes that table A cell (clamped 0-64) and sends the new value at once. On variant A 0-2 it writes store `+0x2dc` (s16, -128..128) instead, whose role is not traced.
- Meaning (inferred): an attenuator in the TX drive chain, pre-set in receive for the next key-up, indexed by the power step. The same table A byte is the DAC drive factor on the VHF/UHF rows (bands 14-15, as `vu-trace`), while the HF drive factor on these boards comes from table B (as `hf-power`). Where the attenuator sits in the chain, and whether it is in the VHF/UHF path at all, is not known.
- The project's test radio reads variant A 2 (`hf-power`), so it only ever gets the start-up 0.5 dB, so table A has no effect on its HF power. What the part does before it is sent a word is not known.

## 2. PA8, PA15, PI11: a second BK4819 (pin-map "use not traced"; hardware-unknowns rows 16, 35, 57)

- The bus (read in the code). PA15 and PA8 are set up as push-pull outputs with pull-up; a byte routine (`0x08080834`) shifts 8 bits most significant first, data on PI11, PA8 pulsed as the clock. A write (`0x08080894`, 66 callers) turns PI11 to an output, takes PA15 low, sends an address byte and a 16-bit value high byte first, and takes PA15 high. That is the BK4819's 3-wire format (select, clock, bidirectional data), so PA15 is the select, PA8 the clock and PI11 the data line.
- The registers (read in the code; names from the BK4819 register map): a soft reset (0x00 = 0x8000 then 0), 0x37, 0x40, the AGC set (0x10-0x14, 0x49, 0x7b), 0x7d, 0x48, 0x1f, 0x3e, a bandwidth word on 0x43 from a 4-entry table, the frequency in 10 Hz steps split over 0x38 (low 16 bits) and 0x39 (high), then a receive-on sequence (0x37, 0x30). Others written: 0x36 (PA), 0x3b-0x3d, 0x41, 0x47, 0x7e, 0x52.
- The PB13 BK4819 writer on SPI2 is also there (73 callers), so the code drives two BK4819-class chips on two buses.
- When (read in the code): only on entering mode 8 (DFM, `stock-377-7.md` § 2). The mode setter runs a one-time set-up (guarded by a done flag) that resets and programs this chip, tunes it to the VFO frequency (`ts+0x50`), then makes the same expander path switches `stock-377-7` § 2 lists (path 0 off, path 4 on); leaving mode 8 reverses the two switches. It is also re-tuned from three other places (`0x08074cac`, `0x080810d0`, `0x0808115a`, callers not read).
- Meaning (inferred): DFM's analog FM runs on this second BK4819, tuned by the main MCU directly, not through SCT3258 packets. That it is the chip on the DMR module (the owner's photo, row 16) is inferred from it being set up only for DFM. This also answers row 57's "who sets the module's frequency" for DFM (the main MCU, in 10 Hz steps on 0x38/0x39); for DMR digital it does not.
- Settle on a radio: the select on PA15 while switching to DFM and back, or GPIOI's mode bits for pin 11 changing.

## 3. Row 35's other pins

PC7, PF10, PG6, PG11, PH15, PI0, PI10 and the input PH14 are the SCT3258 host port and its start-up lines (`docs/dmr-design.md`, rows 28 and 55); the V3.7.6 image drives them the same way. Left open from the list: PH1 and PH4.
