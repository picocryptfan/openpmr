# radio-trace: the app list's selection, MESSAGE, RADIO's audio and chip

Corrected 29 Nov 2026 by jt-recheck: the app case list in § 1 (0 DMR ... 5 MESSAGE ... 11 ABOUT) is the app list's selection switch, a tbb at `0x080592c4` (cases 0-11, every number and target as given); the close dispatcher `0x08059430` switches on the mask value `ts+0x64` instead (values 1-32 by table, 0x100 and higher by compares).

Brief: `docs/briefs/radio-trace.md`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and a small call-site scan in the job's analysis folder (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build, no code changed. `ts` = `0x2405d3a0`. Written 29 Nov 2026 UTC.

## Commits
`11a4dcd` this report (first findings); `1919a2c` `docs/stock-firmware.md` (RADIO and MESSAGE rows, gap 5); then this report.

## Brief against the code
`0x0806b0f0` and `0x0806b094` are not RADIO's: they open and close a network connection (an address from 4 bytes and a port, five callbacks cleared, a close), reached from NETWORK's toggle `0x0805914c`. RADIO's own routines are below.

## 1. The app list (high)
- `0x08091604` is the list's dialog callback (handed to the dialog create call at `0x08092f56`): it builds the icon view and drops notifications. The selection is handled in `0x080592b4` (reached by pointer): it reads the icon view's selection (`0x080ae678`) and switches on 0-11 (table at `0x080592c8`).
- Each app has a toggle routine and a bit in `ts+0x64` (the open-screen mask); the close dispatcher `0x08059430` calls one per bit. Cases: 0 DMR `0x08053cf8`; 1 A-CALL `0x08053dd0` (bit 0x400); 2 DIR `0x0808f9ac` (bit 0x20); 3 NETWORK `0x0805914c` (0x2000); 4 FHSS `0x08058de4` (0x1000); **5 MESSAGE: nothing, straight to the common exit**; 6 MUSIC `0x08058d28` (0x40); 7 VSWR `0x08058f08` (0x80); 8 APRS `0x08059098`; 9 RADIO `0x080579ac` (bit 0); 10 SET built inline (bit 0x10); 11 ABOUT `0x08059204` (0x100). DMR, DIR and RADIO open only while `ts+0xaf` is 0 (the TX state, medium on the name).

## 2. RADIO's audio (high on the calls, medium on what each line switches)
Open (`0x080579d0`): `ts+0x64` bit 0 and `ts+0x5d` set; flag `ts+0x1e1` bit 1 set (`0x0804ac30(1)`, meaning not traced, low); switch index 0 off (`0x0806d418(0,0)`: exp 0 bit 14 low); screen built; chip powered up and volume set (§ 3); audio source state 3 (`0x0805ccc4(3)`); switch index 2 on (`0x0806d418(2,1)`: exp 0 bit 10 high).
Close (`0x08057a92`): chip register 02h written 0 (power down, `0x0805f088` on the random-access address); source state 2 (`0x0805ccc4(2)`, the same call the PTT release makes at `0x08047684`); bit 0 cleared; index 2 off, index 0 on (exp 0 bit 14 high, which also sets exp 2 bits 11-13 to 1, 1, 0); flag bit 1 cleared; `ts+0x5e` = 1, `ts+0x5d` = 0. So the receiver's audio comes back by undoing each step; the SAI stream is not stopped or muted by RADIO.
Source state (`0x0805ccc4`): states 2, 3 and 4 write code 6 then 4 into exp 6's low nibble (`0x0805cc00`, which sets exp 6 bit 12 and pulses exp 5 bit 14 low to latch it; corrected by expander-audit) and two bits from `0x0805ef10(n)` to exp 5 bits 9 and 13: n 0 gives 0, 0 (receiver); RADIO's n 1 gives bit 13 only, or bit 9 only when `ts+0x5cf` (a variant byte) is 2 or 3. State 0 (PTT key) writes code 5, state 1 code 7.

## 3. RADIO's chip (high on the register use, medium on the exact part)
- Driver `0x0806b450(dir, buffer, n)`: dir 0 writes n bytes from register 02h up (8-bit address 0x20), dir 1 reads from 0Ah up (0x21); `0x0806b448(ms)` waits. Shadow of registers 02h-05h at `0x2405d1fc`.
- Power up `0x0806b59c`: register 02h = soft reset, read 10 bytes (0Ah-0Eh), pick by the id word (0x5801, 0x5802/0x5803, other) a start table of 36 or 104 registers, written after a 200 or 600 ms wait; then tune 93.8 MHz (a constant, not the saved frequency: low, a device run would show it).
- Tune `0x0806b560(f)` (f in 10 kHz): channel = (f - base) / step, base 87.0 or 76.0 MHz from BAND, step 100 or 50 kHz from SPACE (SPACE 1, 200 kHz, is treated as 100); sets DHIZ, CHAN and TUNE, writes 02h-03h, waits 50 ms, never polls STC.
- Volume `0x0806b4b8(v)`: VOLUME bits of 05h = v (0-15), TUNE cleared, writes 02h-05h from a copy, 50 ms wait. No mute command: closing powers the chip down.
- Up/down `0x08052908`: `ts+0x8c` steps 100 kHz within 88.0-108.0 MHz. No stereo, signal-strength or RDS read in this driver.
- A second driver (`0x0805ef60` write, `0x0805ef8a` read, 7-bit 0x11) has on (0xC001), off, seek with direction, tune and reads of 0Ah/0Bh (`docs/reports/synth.md`); its routines (`0x0805efba`, `0x0805f05c`, `0x0805f0e4`) are called from `0x0805f200` and `0x08055a60`, not from RADIO's open: not traced.
- Saved: UHSDR descriptor rows 286 (id 33, `ts+0xa0`, volume, default 6, 0-16) and 287 (id 32, `ts+0x8c`, frequency, default 93.8 MHz, 50.00-110.00 MHz), stored by the settings save. No presets.

## Hardware facts for docs/hardware-reference.md
- Exp 0 bit 14 (`0x0806d418` index 0): low while RADIO is open, high on close; exp 0 bit 10 (index 2): high only while RADIO is open. Guess: receiver audio and FM chip audio enables (medium).
- Exp 5 bits 9 and 13: a two-bit audio source select (0, 0 receiver; RADIO one bit, which one by variant byte `ts+0x5cf`); exp 5 low nibble a code set on every RX/TX/RADIO change (medium).
- The FM chip answers at 7-bit 0x10 (sequential) and 0x11 (random access) on PH7/PH8 (high, two drivers).

## Lines for a broadcast FM job
- Chip: soft reset, power on (02h: DHIZ, DMUTE, ENABLE), band 87-108 MHz, 100 kHz spacing, tune by CHAN with TUNE and wait for STC (the stock only waits 50 ms), volume 0-15 in 05h; power down (02h = 0) on close. Read the chip id first; datasheet start values, not the stock's tables.
- Audio: on open, exp 0 bit 14 low, exp 5 source bits to the FM setting, exp 0 bit 10 high; on close the reverse, then the normal RX source. Only on receive; refuse PTT while open or close first.
- Save: last frequency (default 93.8 MHz) and volume (default 6), as UHSDR settings ids of our own; no presets in the stock.

## Device run would confirm
1. Open RADIO with a logic probe on PH7/PH8: reset, id read, start table, tune to 93.8 MHz even when the saved frequency differs. 2. SWD read of exp 0 and exp 5 outputs before, during and after RADIO. 3. Choose MESSAGE: nothing changes.

## Checks
`make -C firmware check test` on `7a559ff`: exit 0; cat, txpolicy, calib, expander, rfpath, keys, spipll, eepromcal, bk4819, exp4, tune passed with 0 failures; si5351 and flash store skipped (no fork in this worktree), as before. Docs only; build folder removed.

## Next
Done: all four items. Left: the second driver's callers (`0x0805f200`, `0x08055a60`), the meaning of `ts+0x1e1` bit 1 and `0x0804a850`; then a device run as above.
