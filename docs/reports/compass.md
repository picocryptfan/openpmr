# compass: the stock's compass and motion sensor, found and driven

Branch `compass` (main and fork). Written 9 Dec 2026 UTC. Stock: the V3.7.6 app from the SWD backup (`tools/stock-ana.sh`).

## The stock (static trace; high unless marked)
- Bus: the soft I2C on PH7/PH8 with the expanders (handle 0x240020A4). Probe 0x0805FD18 at start-up, in this order: WHO_AM_I (7-bit 0x68, reg 0x75) = 0x71/0x73 gives type 1; else an address-only probe (0x0806D950, soft path 0x0805DD5C) of 8-bit 0x32 (7-bit 0x19; the address is byte 5 of the table at RAM 0x24000B60, initialised 00 00 01 68 02 32 00 00) answering gives type 2; else WHO_AM_I = 0x68/0x69/0x98 gives type 3; else 0. This corrects `gps-trace.md`, which had types 2 and 3 the other way round and called type 2 an MPU-6050.
- Type 1, MPU-9250 class (0x08065668): 0x6B=0x80, 100 ms, 0x6B=0, 0x1B=0x1B, 0x1C=0, 0x19=19, 0x1A=4, 0x38=0, 0x6A=0, 0x23=0, 0x37=0x82 (bypass), WHO_AM_I check, 0x6B=1, 0x6C=0, 0x19=19, 0x1A=4; AK8963 at 0x0C: WIA (reg 0) = 0x48, 0x0B=1, 50 ms, 0x0A=1. Then InvenSense's DMP/MPL init 0x080628F0, called 5 times unless it returns 11; flag `S`+0x59F (S = 0x2405D3A0) = 1. Heading and attitude from the MPL's fusion (gps-trace, medium-high).
- Type 2, LSM303DLHC class (0x0805F920, returns 2 into `S`+0x59F, 0 when the first write fails): accelerometer 0x19: 0x20=0x37, 0x23=0; magnetometer 8-bit 0x3C (7-bit 0x1E): 0x01=0xA0, 0x02=0. Reads: magnetometer 0x0805F938 (6 bytes from 0x03, X Z Y high byte first; gain read back from 0x01 and divided by a table at 0x0805FA50 of 1100, 980, 400, 450, 855, 670, 330, 230, times 1000.0: milligauss; which entry 0xA0 picks not traced); accelerometer 0x0805FA70 (6 bytes from 0xA8, CTRL_REG4/5 from 0xA3 for endianness, FIFO and scale). 0x0805FBB8 then takes the vector's length, calls 0x080CB070 four times and 0x080CB010 twice in double precision (which libm functions: not settled; tilt compensation likely, not confirmed).
- Type 3, MPU-6050 class (0x08065128): WHO_AM_I recheck, 0x6B=0, 0x19=7, 0x1C=0, 0x1B=0; no magnetometer.
- Screen (0x0808F9AC, the type-2 branch at 0x0808FB5E-0x0808FC16): reads both, draws the result (0x080654C8), prints `P:%2f` and `R:%2f` (pitch, roll) and `%1dmPa` (a pressure from 0x08060AE4/0x08060B18: an unknown sensor), and `INSERT 9D MODULE` when absent: the sensor is a plug-in 9-axis module. Calibration: none saved (type 2 none; type 1 the MPL's RAM state). No declination.
- Which part is fitted: not settled by the code (it takes any of the three); the probe below settles it.

## Next
- Probe glue, driver glue, app, panelsim, checks.
