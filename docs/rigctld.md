# Other programs through the app (Hamlib NET rigctl)

The desktop app can serve Hamlib's rigctld network protocol on `127.0.0.1`, so WSJT-X, JS8Call, fldigi and loggers tune and key the radio through the app while the app keeps the radio's USB link. Any Hamlib version works: the programs use Hamlib's "NET rigctl" model (number 2), which talks to the app the same way it talks to `rigctld`.

It is off by default, and only in the desktop app (a browser page can't listen on a port).

## Turn it on

1. Connect the radio in the app and take control of it (key `C`).
2. Open Settings, This app, "Other programs (Hamlib)", and tick "Let other programs on this computer use the radio". The port is 4532 unless you change it.
3. The line under it says `On at 127.0.0.1:4532` when the server is listening.

Reads (frequency, mode, meters) work while the app only listens. Tuning, mode changes and PTT need the app to have control, and answer "rejected" without it.

In DIG-U and DIG-L (WSJT-X's `Data/Pkt`) the radio sends the program's sound with "TX audio from" (Settings › Transmit) on mic or USB audio, and never the microphone. In USB, LSB, AM and FM set it to USB audio before you send from any of these programs: it starts on mic, and then the radio sends the microphone. Up to test.15 DIG-U and DIG-L sent nothing. <!-- TX -->

## WSJT-X and JS8Call

Settings, Radio:

- Rig: `Hamlib NET rigctl`
- Network Server: `127.0.0.1:4532`
- PTT Method: `CAT`
- Mode: `Data/Pkt` for DIG-U (or `USB`; the sideband is your choice). Up to test.15 use `USB`: in DIG-U and DIG-L those builds key the radio and send nothing. <!-- TX -->
- Split Operation: `Fake It` or `None`. The link can't turn the radio's split on or off, so `Rig` works only when you've set split on the radio yourself.

Then press "Test CAT".

## fldigi

In fldigi's configuration, Rig Control, Hamlib: tick "Use Hamlib", Rig `Hamlib NET rigctl`, Device `127.0.0.1:4532`, then tick "PTT via Hamlib command" and press Initialize.

fldigi sends nothing to Hamlib while it transmits, so the app's quiet time would end its longer transmissions. In the app, under Other programs (Hamlib), set "Unkey a quiet program after" longer than your longest fldigi transmission (5, 10 or 30 min), or Off. With Off, a key-up ends only when fldigi unkeys or disconnects or the server stops, and the radio's TX timer is the only time limit: turn it on as the backstop.

## Other programs and scripts

Anything that speaks to `rigctld` works with host `127.0.0.1` and port 4532. From a shell, with Hamlib installed:

```
rigctl -m 2 -r 127.0.0.1:4532 f m l STRENGTH
```

## Who can reach it

The server listens on 127.0.0.1 only, so other machines can't reach it unless someone sets up a forward. It has no password, as Hamlib's own rigctld: while it's on, any program, and any other user signed in to this computer, can tune the radio and key it. Turn it off when no program needs it. A connection that starts like a web request (an HTTP request line or header) is closed before any command runs, so a web page can't drive it. So is one that sends a byte that is not plain text (a control byte other than CR, LF and tab, or one past ASCII), before that line runs. At most 16 programs connect at once.

## What it maps

| Hamlib | The radio, over the link |
|---|---|
| `f`, `F` frequency | STATE's RX frequency; STATE_SET RX |
| `m`, `M` mode and passband | LSB, USB, CW, AM, FM, PKTLSB (DIG-L), PKTUSB (DIG-U); the passband is the filter width (0 leaves it). A mode set holds through the next `F`, onto another band too; an `F` alone takes the band's sideband |
| `v`, `V` VFO | which VFO is in use; only that one can be picked |
| `t`, `T` PTT | the app's own PTT, so the radio's TX lock, TX range and every protection apply. An unkey (`T 0`) always goes to the radio, whoever keyed it: it ends the app's key-up or an APRS send, and locks VOX if VOX is transmitting or was within the last 10 seconds. A program that disconnects while it keys the radio unkeys it. A key-up also ends when the program has sent nothing for the quiet time, the app's "Unkey a quiet program after" setting: 2 min by default, above the longest poll interval WSJT-X and JS8Call offer (99 s), so their WSPR and FST4W transmissions go on while they poll; or 5, 10 or 30 min, or Off. A change applies from the next key-up. The app sets no other time limit, and the radio's TX timer, when on, ends a key-up as it does any. fldigi stops polling Hamlib while it transmits: set the quiet time above its longest transmission, or Off (see fldigi above). While one program holds PTT, another's `T 1` is rejected; any program's `T 0` unkeys. A program keys while the app is in the background: leaving the page ends only the page's own PTT |
| `s`, `S`, `i`, `I` split | split and the TX frequency are read; the TX frequency is set only while split is on |
| `l RFPOWER`, `L RFPOWER` | the power step, 1 to 25 as 0.04 to 1.0. With "100 % means 20 W" on (Settings › Transmit, off by default), it is watts instead: 1.0 is 20 W, 0.25 is 5 W, and 0 sets 0.1 W. The rest of this row is for the step. `l` reads the step in use. On test.13 to test.15 with Low power off it can be higher than the one a program set: those builds go no lower than their own tuner's lowest step for the band |
| `l STRENGTH` | the S-meter in dB over S9 (S9 is -73 dBm below 30 MHz, -93 dBm above) |
| `power2mW`, `mW2power` | what a power gives, in mW, and back. With "100 % means 20 W" on, 1.0 is 20000 mW on every band: what is set, not what the band gives. With it off, only for the power in use on the frequency in use, because the radio tells no other step's watts. Anything else is `RPRT -11`, as on a radio whose firmware doesn't tell its watts. Hamlib's own client (`rigctl -m 2`) shows that as an error, never as a figure |
| `l SWR`, `l RFPOWER_METER_WATTS` | the meters while transmitting |
| `u`, `U TUNER` | the settings row "Antenna tuner", on or off |

Everything else answers `RPRT -11` (not available): split on or off, the other VFO, the split mode, `RFPOWER_METER` (the link has no full-scale watts), and every other level and function. SWR answers `RPRT -11` while receiving, since the radio has no reading then.

A program that uses Hamlib's own PMR-171 driver on the radio's USB port doesn't go through the app. There `l RFPOWER` gives back the value the program last set, not the step in use, so it can't show a step the radio raised.
