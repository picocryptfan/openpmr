# test-record: report

`docs/test-record.md` written from the brief's files; docs only, nothing run, no device.

- Rows: group A (install and way back) 11 (A0-A10); group B (TX protections) 15 (B1-B15); group C (ships as ready) 15 (C1-C15). Total 41.
- Need a script or build: A8 (a sector 0 hash row and a serial EEPROM read over SWD: `eeprom-cache` reads only the stock's RAM copy), A9 (an image that forces "unknown board"), B8 (a compare of the stock's `tune` and our `diag`), B9/B13 (SWD read of the DAC, expander 2 and PB1/PA9 after a trip; the trip path doesn't drive PB1, PA9 or DAC channel 1 yet), B10/B11 (forced temperature and battery readings), B14 (the per-band power limits from the calibration, no values).
- Roadmap items without a row: none. "New screen as the mockup" (C5) and "tried on air with an SDR" (C14) have rows but no pass mark beyond what the roadmap says.
- Guesses: A1's update key (BAND, per `docs/install.md`), A7 (an interrupted install) is my addition, optional, and the BAND-versus-Power order in A1.
- Next: the owner reads the file once; build the scripts above before the device session.
