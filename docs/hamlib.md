# Hamlib with OpenPMR

Programs such as WSJT-X, JS8Call, fldigi and most loggers control radios through Hamlib. Hamlib 4.7.2 has a driver for the PMR-171 (model 40001, GUOHETEC) that sets and reads frequency, mode, VFO and PTT. It reads no meters, cannot set the TX power, and its split sends a command the radio ignores.

`tools/hamlib/pmr171-levels.patch` adds to that driver, using the radio's own CAT commands (`firmware/cat/cat_proto.h`):

| Hamlib | Command | What it does |
|---|---|---|
| `L RFPOWER` (set) | 0x28 | Sends 0-1 as 0-100. The radio turns that into its power step for the power range it is in (below). |
| `l RFPOWER` (get) | none | No command reads the setting back, so the driver returns what it last set, and an error before the first set. |
| `l RAWSTR`, `l STRENGTH` | 0x2D | The S-meter count, 1-33 on UHSDR's table (1 below S1, half S-units to 18 at S9, then 5 dB a count to 33 at S9+75), and the same in dB over S9 (S0 is -54). In TX the radio sends the power bar instead, so both read S0 then. |
| `l RFPOWER_METER` | 0x2D | In TX, the power bar as a share of its full scale (127); 0 in receive. |
| `l SWR` | 0x2D | The SWR of the last transmission, held through receive. An error when the radio's TX meter is set to ALC or audio. |
| `U TUNER`, `u TUNER` | 0x21 | Turns the tuner on or off. |
| `S` (split) | 0x1C | Split on or off. The radio transmits on the VFO it is not receiving on. |

Patched against Hamlib master at `814b01163` (21 Dec 2026). Master already has the status frame length fix (`7b71d0d27`) that 4.7.2 lacks; without it, frequency reads fail on firmware 3.7.6 and on OpenPMR.

## Limits

- Power: Hamlib's value x 100 goes out as 0-100. In power range 0 the radio takes that / 5 (0-20), in range 1 / 10 (0-10), and maps it to its step 1-25 rounded down (`cat_power_step`). So 0.5 is step 12 in range 0 and step 12 in range 1, 1 is step 25 in both, and anything under 0.10 is step 1.
- Watts: the power bar is forward watts x 16 in power range 0 and x 70 in range 1, stopping at 127. The range is not in any reply, so the driver gives a share of the bar, not watts.
- SWR: the radio sends SWR x 4 in 6 bits, so 15.75 is the most it can show.
- Tuner: the radio takes 0x21 with 0 or 1 as a short press of its TUNE key, which switches the tuner on if it is off and off if it is on, and no reply carries the tuner's state. A press from an unknown state could do the opposite of what was asked (the radio run of 21 Dec 2026 found it: the tuner was on at open, so `U TUNER 1` turned it off). So the driver refuses a set ("Feature not available") until it knows the state: give the state the radio shows with the config `tuner` (`rigctl -C tuner=on`, or `off`). After that it presses only when the state asked for differs, and `u TUNER` returns its own record. If you press TUNE on the radio, the record is wrong until you give the state again.
- RFPOWER and TUNER are remembered per Hamlib session: each `rigctl` run starts with neither known, unless `-C tuner=` gives the tuner's. Run `rigctld` to keep them across programs.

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

It runs the 33 rows that pass with 4.7.2, with split checked on 0x1C, and adds rows for each level and the tuner. With a `rigctl` that lacks the patch, it runs the 33 rows as before.

State on 21 Dec 2026: the patched driver compiles without warnings; the new rows have not run yet, and nothing in the patch has run on the radio.
