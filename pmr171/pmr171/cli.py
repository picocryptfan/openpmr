# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""`python -m pmr171` — probe, monitor, read/write from the command line."""
from __future__ import annotations

import argparse
import sys
import time

from . import Radio, SerialTransport, Mode
from .protocol import Span


def _mk_radio(a) -> Radio:
    if a.ble:
        from .transport import BleTransport
        t = BleTransport.connect(address=a.ble if ":" in a.ble else None,
                                 name=None if ":" in a.ble else a.ble)
    elif a.port:
        t = SerialTransport(a.port, a.baud, dtr_rts=True if a.dtr else None)
    else:
        t = SerialTransport.autodetect(baud=a.baud, dtr_rts=True if a.dtr else None)
    return Radio(t)


def cmd_probe(a):
    with _mk_radio(a) as r:
        dt = r.get_device_type()
        st = r.get_status()
        pa = r.get_params()
        if not (st or dt or pa):
            print("no reply — check CAT menu / baud / --dtr", file=sys.stderr)
            return 1
        print("comms OK")
        if dt is not None:
            print(f"  device-type : {dt.hex(' ') or '(empty)'}")
        if st:
            print(f"  state       : {'TX' if st.tx else 'RX'}")
            print(f"  VFO A       : {st.vfo_a_hz:>11} Hz  {st.vfo_a.name if hasattr(st.vfo_a,'name') else st.vfo_a}")
            print(f"  VFO B       : {st.vfo_b_hz:>11} Hz  {st.vfo_b.name if hasattr(st.vfo_b,'name') else st.vfo_b}")
            print(f"  supply      : {st.voltage:.1f} V")
            print(f"  UTC         : {st.utc}")
            print(f"  filter/span : {st.filter_bw_index} / {Span(st.span).name if st.span < 6 else st.span}")
            print(f"  modules     : "
                  + " ".join(k for k, v in (("BT", st.bt), ("GPS", st.gps),
                            ("LoRa", st.lora), ("e-compass", st.ecompass),
                            ("hi-power", st.high_power)) if v))
            if not st.meter_is_po and st.s_meter_db is not None:
                print(f"  S-meter     : {st.s_meter_db:+d} dB")
        if pa:
            print(f"  params      : svol={pa.svol} sql={pa.sql} rfg={pa.rfg} "
                  f"agc={pa.agc} nr={pa.nr} nb={pa.nb} ref={pa.ref_level}")
    return 0


def cmd_monitor(a):
    with _mk_radio(a) as r:
        try:
            for ev in r.monitor(period=a.period):
                if isinstance(ev, tuple):
                    print(f"[spectrum {len(ev[1])}B]")
                    continue
                print(f"{time.strftime('%H:%M:%S')}  "
                      f"{'TX' if ev.tx else 'RX'}  A={ev.vfo_a_hz} B={ev.vfo_b_hz}  "
                      f"{ev.voltage:.1f}V  "
                      f"{'S'+str(ev.s_or_po_raw) if not ev.meter_is_po else 'PO'+str(ev.s_or_po_raw)}")
        except KeyboardInterrupt:
            pass
    return 0


def cmd_channels(a):
    with _mk_radio(a) as r:
        for ch in r.scan_channels(a.first, a.last):
            tag = "split" if ch.split else "     "
            print(f"{ch.index:4d}  {ch.rx_hz:>11}  {tag}  "
                  f"rx={ch.rx_ctcss_hz or '--':>5}  tx={ch.tx_ctcss_hz or '--':>5}  {ch.name}")
    return 0


def cmd_get(a):
    with _mk_radio(a) as r:
        st = r.get_status()
        if not st:
            return 1
        print({"freq": st.vfo_a_hz, "mode": st.vfo_a.name if hasattr(st.vfo_a, "name") else st.vfo_a,
               "ptt": st.tx, "voltage": st.voltage}[a.what])
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser("pmr171")
    ap.add_argument("--port"); ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--ble", metavar="ADDR|NAME")
    ap.add_argument("--dtr", action="store_true")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("probe")
    m = sub.add_parser("monitor"); m.add_argument("--period", type=float, default=0.3)
    c = sub.add_parser("channels"); c.add_argument("--first", type=int, default=0)
    c.add_argument("--last", type=int, default=200)
    g = sub.add_parser("get"); g.add_argument("what", choices=["freq", "mode", "ptt", "voltage"])
    a = ap.parse_args(argv)
    handler = {"probe": cmd_probe, "monitor": cmd_monitor,
               "channels": cmd_channels, "get": cmd_get}[a.cmd]
    try:
        return handler(a)
    except (OSError, ImportError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
