# cat-0x51-0x0e-0x1f: CAT 0x51 is a system-settings write, and two ops the inventory was missing (0x0E, 0x1F) (static, V3.7.6)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. RAM addresses are real.

Static analysis of V3.7.6: read in the code, not checked on a radio.

Independent static RE of a stock PMR-171 image (UHSDR ForQ900-H7-V6-171, **V3.7.6**), contributed from outside the project. It settles the `0x51` meaning that `docs/reports/cat-unknown.md` had as "not known", and adds two live CAT ops, `0x0E` and `0x1F`, that no stock-CAT doc listed. Addresses are from the V3.7.6 image, so they differ from the V3.7.2 backup in `cat-unknown.md`. Tool: `arm-none-eabi-objdump` on the raw image. The dispatch table (104 entries at `0x080583a6`) was read directly; of its 79 live entries, these three were the gaps left in the project's docs.

## 0x51 - a batch system-settings write

Handler `0x08049bf8` (reached from the dispatch table's 0x51 entry). It needs at least 13 data bytes and returns without doing anything if the frame is shorter. It applies several settings in one go through the same per-item setter the on-screen menu uses (`0x080444dc`), plays the key beep, and the values land in the settings store (the block at `0x24018628`, not `ts`). The ranges it clamps the incoming bytes to, read from the image's own compare constants: a beep level 0-20, two 0-5 levels, a fan-start temperature 30-70, a VSWR limit 1-10, a calibration word whose real range is 150-800 but which arrives in a single byte (so only 150-255 can reach it), a 40-61 field, and a 0-100 field. One bit of the first byte sets the transmit-disable flag (through that same per-item setter).

It calls no key-up or PTT path. Its settings RAM is disjoint from the 0x50 handler's (`0x08049e40`): the two share only `ts`, so in V3.7.6 this op is not writing 0x50's swept-range block and does not key.

This is the op `cat-unknown.md` marks "not known (works with 0x50's sweep: medium)", traced there in the V3.7.2 image (handler `0x08049404`, a write to `0x24017408` just after 0x50's block, then a 23-case apply switch). The V3.7.2 guess that it shares 0x50's block and may key does not hold in the V3.7.6 image: the handler is a different routine, it writes a different region, and it keys nothing. Whether that is a V3.7.2-to-V3.7.6 change or the earlier guess is worth a look on the V3.7.2 image; the byte-to-row order is not pinned down here, since the writes go by index through the menu setter.

## 0x0E - set the line-out gain

Handler `0x0805856a`. It takes a byte the factory burn-in routine stores (`ts+0x51A`), adds 50, clamps the result to 50-80, and writes it as the line-out gain (`ts+0x1E`, the field the line-out menu item and the gain display both read). It then applies the gain through the line-out volume codec call and redraws the line-out-gain display. Echoes.

## 0x1F - DSP display-window control

Handler `0x0805898e`. Gated by the mode byte `ts+0xB3`: if that is 5 it returns with no reply. In the first path it sets the window mode `ts+0x1A9` to 2, clamps the burn-in byte `ts+0x51A` to 0-15 into `ts+0x1B2`, and redraws the DSP window. A second path, chosen by the current demodulator mode (the object at `+0x110`, its `+0x1C` being 2 or 4), sets the window mode to 3 and writes a scale into `ts+0x1B8`: either the current value clamped with a floor of 200, or the burn-in byte times 400 plus 200. It redraws the DSP window.

Both `0x0E` and `0x1F` read the same factory-burn-in byte (`ts+0x51A`), so they read like factory/service commands rather than everyday CAT.
