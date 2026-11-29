# gps-trace: the GPS module, the compass and the clock, as the stock drives them

Corrected 29 Nov 2026 by jt-recheck: GPS_TRANS is SET row 0x13 (19) only; row 0x12 (18) is DBM_EN (`ts+0x259`).

Brief `docs/briefs/gps-trace.md`. Stock app from the SWD backup (`tools/stock-ana.sh`). No code changed, nothing built. `S` = the settings block as in earlier reports.

## Commits
- 3f1f647 first report; 6b19eff `docs/stock-firmware.md` rows (HOUR/MINUTE/SECOND, GPS_TRANS, the GPS paragraph); then this report's final commit.

## 1. Compass and motion sensor (medium-high)
- Bus: the soft I2C on PH7/PH8, shared with the expanders and the Si5351. The driver's read and write (0x08065534, 0x0806555C, 0x08065584) pass handle 0x240020A4 to the wrappers 0x0806D974/0x0806D9C4/0x0806DA64, which use the hardware I2C only when the handle's instance is I2C3; that same handle serves the Si5351, and none holds I2C3 (hardware-reference). High.
- Probe at boot (0x0805FD18, returns the type): reads WHO_AM_I (register 0x75) at 7-bit 0x68. 0x71 or 0x73: type 1, an MPU-9250/9255 class part. 0x68, 0x98 or 0x69: type 2, an MPU-6050 class part, own set-up 0x0805F920. Type 3: an address from a small table answers a bus probe, then 0x08065128 rechecks WHO_AM_I. None: type 0. High for the ids, medium for type 3.
- Type 1 set-up: 0x08065668, then the InvenSense motion driver with its DMP and MPL library (source path string `.../MPU9250/DMP/mllite/mpl.c`, `inv_init_mpl`, `inv_start_mpl`, `eMPL 5.1`), function 0x080628F0, tried up to five times; `S`+0x59F = 1 when the part set up. Driver init: gyro +-2000 dps, accel +-2 g, low-pass 42 Hz. Then sensors on, FIFO gyro and accel, 100 Hz sample rate, compass 10 Hz; DMP firmware loaded, orientation set, DMP features 0x173 (6-axis low-power quaternion, tap, orientation, raw accel, calibrated gyro, gyro calibration), DMP FIFO 100 Hz, self-test, DMP on. Each step has its own error code 2-11. High.
- Magnetometer: the driver's compass set-up (0x08061BF4) puts the MPU in bypass, scans 7-bit 0x0C-0x0F for WIA = 0x48 (AK8963 class, inside the MPU-9250), sets 16-bit mode, reads the three fuse-ROM sensitivity bytes. High.
- Heading and attitude (medium-high): the getter 0x08062A58 reads the DMP FIFO (gyro, accel), the magnetometer registers, feeds the MPL, runs its fusion and takes its Euler output: three floats scaled from Q16 (roll, pitch, yaw = heading). The 9-axis fusion is tilt-compensated by design; no declination step seen in the getter (medium). Calibration: the MPL's own compass and gyro calibration, kept in its RAM state; no save to the EEPROM or flash traced (low).
- Read rate: menu 3 (0x0808F3F0 prologue) calls the getter up to 10 times, 10 ms apart, until it succeeds, on each screen refresh; nothing else reads it in the background (medium).
- Absent: probe returns 0, `S`+0x59F stays 0, CAT 0x0B d21 bit 3 clear. What menu 3 draws then: not traced.

## 2. NMEA parser (medium)
- CASIC module (type 2): 0x08060740 takes the USART2 line buffer (0x0809472C); over 10 bytes, 0x08060540 parses it as `$GNGGA` into a GPS block (0x240368F8, medium), field by comma index (0x0805FDD0, 0xFF when missing). Field 1 time to bytes +6/+7/+8 (h, m, s), 2 latitude +0x0C (integer, scaled), 3 N/S +0x10, 4 longitude +0x14, 5 E/W +0x18; fields 6, 7, 9 (fix, satellites, altitude; altitude at +0x30, signed) read after. A fix flag byte is cleared when field 1 is empty and set when it parses (medium).
- Checksum: no `*` (0x2A) compare in the parser's range 0x08060000-0x080607FF: not checked (medium).
- Speed and heading with CASIC: none. Only GGA is parsed; the screen's CASIC branch draws no speed. RMC (0x08060184) and VTG (0x080604A4) are parsed only on the Quectel path, polled by AT (0x08060380 RMC, 0x080604F0 VTG, 0x08060454 GGA). Medium.
- Parsing runs from the menu 3 screen (0x0808F3F0) and the main-loop poll 0x08052954 (item 5).

## 3. Clock (medium)
- 0x0805624C (a screen routine; callers include the 5-byte CAT parser 0x0803A790 and 0x08056728): when `S`+0x59D (module type) is non-zero and the fix flag (0x08060370) is set, it copies GPS h/m/s into the RTC through 0x0806E0CC (HAL RTC set, binary, no daylight saving). Each time it runs, not once; no offset or time-zone setting in the path. The clock text 0x08059C52 prints GPS h:m:s straight from the GPS block.
- CAT 0x0B d21 (builder 0x08052FB8, at 0x080530E4): bit 0 `S`+0x45A, bit 1 GPS module found (`S`+0x59D non-zero, not the fix), bit 2 `S`+0x59E (LoRa), bit 3 `S`+0x59F (compass set up), more bits from `S`+0x143 and `S`+0x128. High.

## 4. Pulse (medium-high)
- The EXTI callback 0x08095174 tests pin mask 0x20 (line 5, PB5): it calls the hop sync 0x0803AFF8 (dmr-trace) and 0x0803B488 (sets a pulse-seen flag and, if a hop state flag is set, a second hop flag). No RTC or GPS-time work on the edge. PB5 being the module's pulse output: still a guess until a scope or device run.
- Hop start 0x0803B0EC (via 0x0803B160) and two siblings (0x0803B1FC, 0x0803B428) take the GPS second when the fix flag is set, divide it by a constant and store it as the hop phase (medium; the divisor not read).

## 5. GPS_TRANS (medium-low)
- `S`+0x5E2 has one direct writer: hop start 0x0803B0EC sets it to 1. Readers: the pass-through 0x08094D22, the background GPS poll 0x08052954 (with it set, the main loop parses GGA on CASIC or polls RMC on Quectel), 0x080603B2 (RMC poll), 0x0804D20A, 0x08059E10. So it may be a "GPS in use" flag rather than GPS_TRANS, or the SET row writes it through its generic table; not settled. The forwarded data is each USART2 burst whole (uart-trace), via the 5-byte reply sender.

## 6. Menu 3 screen (medium)
- 0x0808F3F0, two branches by module type. Formats: `%1c:%.5f` (hemisphere letter and decimal degrees, latitude then longitude, each the stored integer over a float divisor), `num:%02d` (satellites), `alt:%.1fm` (altitude, metres), `%.3fkm/h` (speed, Quectel branch only, from VTG).

## Hardware facts for docs/hardware-reference.md
- Motion sensor: soft I2C PH7/PH8 (expander bus), 7-bit 0x68; WHO_AM_I 0x71/0x73 (MPU-9250/9255) or 0x68/0x69/0x98 (MPU-6050 class); magnetometer AK8963 class at 0x0C-0x0F (WIA 0x48) in bypass. Replaces "compass/IMU (MPU-9250)" as unconfirmed-fitted.
- GPS: USART2 RX PA3 / UART4 TX PH13 (uart-trace); PB5 EXTI rising goes to the hop sync only.

## Lines for a GPS job in our firmware
- Port and probe: USART2 RX, UART4 TX, 9600 8N1; send `$PCAS03` GGA-only; GGA seen = CASIC. Quectel AT fallback at 115200 is optional.
- Sentences: parse `$GNGGA` (accept `$GP`/`$GN` talkers) fields 1-7 and 9; check the `*` checksum (the stock doesn't); for speed and course enable RMC/VTG in the PCAS03 command rather than copy the stock's GGA-only set.
- Compass: probe 0x68 WHO_AM_I on the soft I2C; MPU-9250 path with gyro, accel, AK8963; heading from a tilt-compensated fusion; add declination and a stored calibration (the stock keeps none we found).
- Clock: set the RTC from GGA time while a fix holds, as UTC; a time-zone setting is ours to add.

- Device run would confirm: 1. Whether a GPS module answers `$PCAS03` (any `$G` on PA3) and whether 0x68 answers on the soft I2C. 2. A scope on PB5 against the module's pulse.

- Checks: `make -C firmware check test` exit 0 on 6b19eff (docs only after it).

## Next
- Settle `S`+0x5E2: trace the SET row's write path for GPS_TRANS (screen 0x080919FA, rows 0x12/0x13) and 0x0804D20A; read the hop divisor at 0x0803B116; what menu 3 shows with no compass.
