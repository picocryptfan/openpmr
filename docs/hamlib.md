# Hamlib with OpenPMR

Programs such as WSJT-X, JS8Call, fldigi and most loggers control radios through Hamlib. Hamlib 4.7.2 has a driver for the PMR-171 (model 40001, GUOHETEC) that sets and reads frequency, mode, VFO and PTT. It reads no meters, cannot set the TX power, its split sends a command the radio ignores, and it takes a key-up the radio refused for a transmission.

There are two ways to use it. Most programs can go through the desktop app, which shares the radio and needs no patch: [rigctld.md](rigctld.md). This page is for a program that opens the radio's USB port itself, with Hamlib's own PMR-171 driver.

`tools/hamlib/pmr171-levels.patch` adds to that driver, using the radio's own CAT commands (`firmware/cat/cat_proto.h`):

| Hamlib | Command | What it does |
|---|---|---|
| `L RFPOWER` (set) | 0x28 | Sends 0-1 as 0-100. The radio turns that into its power step for the power range it is in (below). |
| `l RFPOWER` (get) | none | No command reads the setting back, so the driver returns what it last set, and an error before the first set. |
| `l RAWSTR`, `l STRENGTH` | 0x2D | The S-meter count, 1-33 on UHSDR's table (1 below S1, half S-units to 18 at S9, then 5 dB a count to 33 at S9+75), and the same in dB over S9 (S0 is -54). In TX the radio sends the power bar instead, so both read S0 then. |
| `l RFPOWER_METER` | 0x2D | In TX, the power bar as a share of its full scale (127); 0 in receive. |
| `l SWR` | 0x2D | The SWR of the last transmission, held through receive. An error when the radio's TX meter is set to ALC or audio. |
| `U TUNER`, `u TUNER` | 0x21, 0x0B | Turns the tuner on or off. On OpenPMR the driver reads the tuner's state from the radio. |
| `T 1` (PTT on) | 0x07, 0x0B | Keys the radio, then reads that it is in TX. If the radio refused, the program gets "rejected" (`RPRT -9`). |
| `S` (split) | 0x1C | Split on or off. The radio transmits on the VFO it is not receiving on. |

Patched against Hamlib master at `814b01163` (21 Dec 2026). Sent to Hamlib on 30 Dec 2026 as [pull request 2473](https://github.com/Hamlib/Hamlib/pull/2473), waiting for its review. Master already has the status frame length fix (`7b71d0d27`) that 4.7.2 lacks; without it, frequency reads fail on firmware 3.7.6 and on OpenPMR.

## Limits

- Power: Hamlib's value x 100 goes out as 0-100. In power range 0 the radio takes that / 5 (0-20), in range 1 / 10 (0-10), and maps it to its step 1-25 rounded down (`cat_power_step`). So 0.5 is step 12 in both ranges, 1 is step 25 in both, and anything under 0.10 is step 1. Steps 26 to 30 can't be reached this way. With "100 % means 20 W" on in the radio's settings, the value is watts instead: 1 is 20 W and 0.25 is 5 W. The radio leaves the power as it was when it can't take the value, and still echoes the command, so `l RFPOWER` can then differ from the power in use.
- Watts: the power bar is forward watts x 16 in power range 0 and x 70 in range 1, stopping at 127. The range is not in any reply, so the driver gives a share of the bar, not watts.
- SWR: the radio sends SWR x 4 and stops at 14, so 14 means 14 or worse.
- PTT: the radio echoes the PTT command whether it keys or refuses (TX lock, TX range, a protection). The driver reads the status until it shows TX, for 1 second at most, since the tuner's relays can hold an HF key-up for up to 630 ms. If the radio stays in receive, the driver sends PTT off, so a late key-up can't stay on, and gives the program the error. Without this part of the patch, a refused key-up reads as TX.
- Modes: the radio has one CW. `M CW` and `M CWR` both set it, and the radio reports the name it was told until the mode changes. CW picked on the radio, or after a start, reads as CW. PKTUSB is DIGI. PKTLSB, RTTY, PSK and WFM have no match in the radio's CAT, and the radio keeps the mode it was in.
- Bluetooth: CAT over Bluetooth can read without asking. Before it changes or keys anything, someone has to allow the connection on the radio; until then such a command gets no answer, and the driver reports an error. USB CAT doesn't ask.
- Tuner: the radio takes 0x21 with 0 or 1 as a short press of its TUNE key, which switches the tuner on if it is off and off if it is on. On OpenPMR the driver asks for the firmware's identity (0xF0) when it opens the port, reads the tuner's state from the status (0x0B, byte 21, bit 6), and presses only when the state asked for differs; nothing needs setting up.
- Tuner on the stock firmware: no reply carries the tuner's state, so a press could do the opposite of what was asked. So the driver refuses a set ("Feature not available") until it knows the state: give the state the radio shows with the config `tuner` (`rigctl -C tuner=on`, or `off`). After that it presses only when the state asked for differs, and `u TUNER` returns its own record. If you press TUNE on the radio, the record is wrong until you give the state again.
- RFPOWER, and TUNER on the stock firmware, are remembered per Hamlib session: each `rigctl` run starts with neither known, unless `-C tuner=` gives the tuner's. Run `rigctld` to keep them across programs.

## Build

Hamlib builds into its own folder, beside the system's copy, never over it:

```
git clone https://github.com/Hamlib/Hamlib ~/Work/hamlib
cd ~/Work/hamlib
git checkout 814b01163
git apply ~/Work/pmr171-open-source/tools/hamlib/pmr171-levels.patch
./bootstrap
./configure --prefix=$HOME/.local/hamlib-openpmr --disable-static --without-cxx-binding
make -j4 && make install
```

Then use `~/.local/hamlib-openpmr/bin/rigctl -m 40001 -r /dev/ttyACM0 -s 115200` (your port may differ), or `rigctld` with the same options for other programs to share.

## Test

`make -C firmware hamlib` drives the CAT code on the host (`tools/catsim`) with `rigctl`. With the patched build:

```
RIGCTL=$HOME/.local/hamlib-openpmr/bin/rigctl make -C firmware hamlib
```

It runs the rows a `rigctl` without the patch runs, with split checked on 0x1C, and adds rows for each level, a refused key-up and the tuner. If only `ptt-refused`, `ptt-refused-vu` and `ptt-late` fail, the `rigctl` was built before the patch's last two commits (its driver version, in `rigctl -l`, is under 20261228.0): build it again.
