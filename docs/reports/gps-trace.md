# gps-trace: the GPS module, the compass and the clock, as the stock drives them

Brief `docs/briefs/gps-trace.md`. Stock app from the SWD backup (`tools/stock-ana.sh`). No code changed, nothing built. `S` = the settings block as in earlier reports.

## Commits
- (running record; filled in at the end)

## 1. Compass and motion sensor (medium-high)
- Bus: the soft I2C on PH7/PH8, shared with the expanders and the Si5351. The driver's read and write (0x08065534, 0x0806555C, 0x08065584) pass handle 0x240020A4 to the wrappers 0x0806D974/0x0806D9C4/0x0806DA64, which use the hardware I2C only when the handle's instance is I2C3; that same handle serves the Si5351, and none holds I2C3 (hardware-reference). High.
- Probe at boot (0x0805FD18, returns the type): reads WHO_AM_I (register 0x75) at 7-bit 0x68. 0x71 or 0x73: type 1, an MPU-9250/9255 class part. 0x68, 0x98 or 0x69: type 2, an MPU-6050 class part, own set-up 0x0805F920. Type 3: an address from a small table answers a bus probe, then 0x08065128 rechecks WHO_AM_I. None: type 0. High for the ids, medium for type 3.
- Type 1 set-up: 0x08065668, then the InvenSense motion driver with its DMP and MPL library (source path string `.../MPU9250/DMP/mllite/mpl.c`, `inv_init_mpl`, `inv_start_mpl`, `eMPL 5.1`), function 0x080628F0, tried up to five times; `S`+0x59F = 1 when the part set up. Driver init: gyro +-2000 dps, accel +-2 g, low-pass 42 Hz. Then sensors on, FIFO gyro and accel, 100 Hz sample rate, compass 10 Hz; DMP firmware loaded, orientation set, DMP features 0x173 (6-axis low-power quaternion, tap, orientation, raw accel, calibrated gyro, gyro calibration), DMP FIFO 100 Hz, self-test, DMP on. Each step has its own error code 2-11. High.
- Magnetometer: the driver's compass set-up (0x08061BF4) puts the MPU in bypass, scans 7-bit 0x0C-0x0F for WIA = 0x48 (AK8963 class, inside the MPU-9250), sets 16-bit mode, reads the three fuse-ROM sensitivity bytes. High.
- Heading and attitude: pending (the data read and the screen use).

## 2. NMEA parser (medium)
- CASIC module (type 2): 0x08060740 takes the USART2 line buffer (0x0809472C); over 10 bytes, 0x08060540 parses it as `$GNGGA` into a GPS block (0x240368F8, medium), field by comma index (0x0805FDD0, 0xFF when missing). Field 1 time to bytes +6/+7/+8 (h, m, s), 2 latitude +0x0C (integer, scaled), 3 N/S +0x10, 4 longitude +0x14, 5 E/W +0x18; fields 6, 7, 9 (fix, satellites, altitude; altitude at +0x30, signed) read after. A fix flag byte is cleared when field 1 is empty and set when it parses (medium).
- Checksum: no `*` (0x2A) compare in the parser's range 0x08060000-0x080607FF: not checked (medium).
- Speed and heading with CASIC: none. Only GGA is parsed; the screen's CASIC branch draws no speed. RMC (0x08060184) and VTG (0x080604A4) are parsed only on the Quectel path, polled by AT (0x08060380 RMC, 0x080604F0 VTG, 0x08060454 GGA). Medium.
- Parsing runs from the menu 3 screen (0x0808F3F0) and one other caller (0x08052954, not traced).

## 6. Menu 3 screen (medium)
- 0x0808F3F0, two branches by module type. Formats: `%1c:%.5f` (hemisphere letter and decimal degrees, latitude then longitude, each the stored integer over a float divisor), `num:%02d` (satellites), `alt:%.1fm` (altitude, metres), `%.3fkm/h` (speed, Quectel branch only, from VTG).

## Next
- Item 1 heading/attitude reads; items 3 clock, 4 pulse, 5 GPS_TRANS; item 7 doc rows.
