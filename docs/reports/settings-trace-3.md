# settings-trace-3: Factory Reset, HAM_AERA's TX side, the VSWR scan, the PA steps and CAT 0x0B's byte 11

Brief: `docs/briefs/settings-trace-3.md`. Stock V3.7.6 image from the SWD backup, read with `tools/stock-ana.sh` and a linear-sweep listing. Nothing built, no device.

## 1. Factory Reset (row 20 of the SET list; medium)

- The row is a YES/NO byte (`0x24017014+0x2e5`, stepped 0-1 at `0x0804405c`), then `0x080499a0` runs. It is not a one-shot reset: the byte stays as set and the value column shows YES or NO from it (`0x0804d224`).
- With YES, `0x080499a0` looks at the 0x74-byte work record (`0x240176c8`). If its first u16 is 0x59, it copies the work record into channel record 1001 (`0x24033cf4`, in the RAM image of sector 14) and recalls record 1001 (`0x080551f8`). Otherwise (`0x08049944`) it marks record 1001 with 0x59, saves the current VFO state into it (`0x08050df0`, the channel save, RAM only) and copies it to the work record. With NO it does nothing.
- While the byte is YES, every channel recall also loads the channel's own stored settings (record bytes 0x64-0x6e into the live state, `0x080553c4`).
- Flash and EEPROM: its own code writes RAM only: no call to the flash erase or program code, no I2C. Record 1001 lives in the RAM image of sector 14, so the change reaches sector 14 at the stock's next user-block save (`0x0806c488`, which runs when its save flag is set; not traced from here). It never writes sector 15 (no app code does, `docs/reports/calib-format.md`) and has no direct path to the serial EEPROM. The static call graph reaches flash and I2C code only through long paths (9 or more calls) inside the recall's retune and mode code, which a static read can't rule out but which are the radio's normal tuning paths. Plainly: it does not erase anything; at most it changes channel record 1001 in sector 14.

## Next

HAM_AERA (item 2), then the VSWR scan, PA steps, CAT 0x0B byte 11, the doc cells.
