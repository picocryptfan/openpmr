# pmr171 — open control library

A clean, dependency-light Python library for the **Guohetec PMR-171** portable SDR
transceiver and its siblings (**Q900, TBR-119, PMR-119, SJR-188, QR20 / Radioddity,
HS2 / Ailunce-Retevis, MX-1000** — all one firmware).

Speaks the native **A5-framed CAT protocol** over USB-C serial, RS-232, Bluetooth SPP,
or BLE. The wire format, CRC, command set and reply structures were reverse-engineered
from the firmware and **cross-validated** against Guohetec's own LGPL Hamlib backend
(`rig 40001`) and the QRadioBLE app. Full write-ups: `../docs/`.

**License: GPL-3.0-or-later** (the stock firmware is a GPLv3 UHSDR derivative; this
project stays copyleft-compatible).

## Install

```
pip install -e '.[serial,ble,dev]'      # from this directory
```

`pyserial` is only needed for the serial transport, `bleak` only for BLE. The
protocol/decoding core has **no dependencies**.

## Use

```python
from pmr171 import Radio, SerialTransport, Mode

r = Radio(SerialTransport.autodetect())        # or SerialTransport("/dev/ttyACM0")
st = r.get_status()
print(st.vfo_a_hz, st.vfo_a.name, f"{st.voltage:.1f} V", "TX" if st.tx else "RX")

for ch in r.scan_channels(0, 50):
    print(ch.index, ch.rx_hz, ch.name)

r.set_frequency(14_074_000)
r.set_mode(Mode.USB)
```

The serial port opens with RTS low and the tool never raises it. A radio still on the stock firmware can key
while RTS is high if its PTT by RTS setting is on, and how the lines reach the radio hasn't been checked on
every system: with a stock radio, turn SET › TX-EN off before using the tool.

BLE:

```python
from pmr171 import Radio, BleTransport
r = Radio(BleTransport.connect(name="PMR-171-BT"))
```

## CLI

```
python -m pmr171 probe                    # one-shot: freqs, mode, voltage, S-meter, modules
python -m pmr171 monitor                  # live status stream
python -m pmr171 channels --first 0 --last 200
python -m pmr171 --ble PMR-171-BT probe
```

## Scope

Read: status (`0x0B`), parameters (`0x2E`), memory channels (`0x41`), device type
(`0x27`), spectrum stream (`7E`).
Write: the standard tuning ops (freq / mode / PTT / VFO / split / power level) and
memory-channel write (`0x40`) — the same surface Guohetec's own Hamlib backend exposes.

It does **not** read or write the radio's config/calibration flash or do anything a
firmware update would — there is no CAT path for that (see `../docs/17`).

## Layout

| module | contents |
|--------|----------|
| `pmr171/protocol.py` | framing, CRC-16/CCITT-FALSE, `Cmd`/`Mode`/`Span` enums, CTCSS + meter cal tables, command builders |
| `pmr171/status.py`   | `decode_status()` (0x0B) / `decode_params()` (0x2E) → dataclasses, bias-corrected |
| `pmr171/channel.py`  | `Channel` ↔ bytes for 0x40 / 0x41 |
| `pmr171/transport.py`| `SerialTransport`, `BleTransport` |
| `pmr171/radio.py`    | `Radio` — high-level API + `monitor()` |
| `pmr171/cli.py`      | `python -m pmr171` |

## Status

`0.1` — protocol/decoding layers fully unit-tested (`pytest`); transports written to
Guohetec's Hamlib backend behaviour but not yet exercised against hardware.
