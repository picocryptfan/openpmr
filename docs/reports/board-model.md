# board-model: report

Brief `docs/briefs/board-model.md`. Branch `board-model` in main (from 1ade52f) and in the fork (from 593d6a96). Static and host only: no device, no openocd.

## Setting 63
- In the stock's config store on the serial EEPROM: setting id n is a big-endian u16 at byte 2n, so 63 is bytes 126-127. Values 0-7 index the name table (0 Q900, 3 TBR-119, 6 PMR-171; enum cat_model). The stock's descriptor allows 0-8 with default 0 (Q900); CAT 0x67 clamps 0-7. Sure for the id and the byte rule (two anchors each, hardware-reference and calib-format); 6 = PMR-171 from the name order (likely).
- `eepromcal_saved_model(img, len)` (firmware/eepromcal): 0-7, or `EEPROMCAL_MODEL_NONE` for len < 128 (failed read), a type or in-use byte `eepromcal_check` refuses, or a value 8-65535. Test `test_saved_model` in test_eepromcal: each model (from a full image, 128 bytes, and a simulated chip read), all 65528 out-of-range values, all 256 type bytes, 255 bad in-use bytes, every short length, no chip, the chip gone part way, no writes.

## Next
- Item 2 (identity takes it), item 3 (fork glue), builds.
