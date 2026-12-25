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


def _fw_updater(a):
    """The updater for `fw`: a USB port reopened by its ids after the writer re-enumerates, or Bluetooth."""
    from .fwupdate import Updater, UsbReopener
    if a.ble:
        from .transport import BleTransport
        return Updater(lambda: BleTransport.connect(address=a.ble if ":" in a.ble else None,
                                                    name=None if ":" in a.ble else a.ble), bluetooth=True, force=a.force)
    port = a.port
    if not port:
        t = SerialTransport.autodetect(baud=a.baud, dtr_rts=True if a.dtr else None)
        port = t._s.port
        t.close()
    return Updater(UsbReopener(port, a.baud, True if a.dtr else None), force=a.force)


def _fw_backup(u, path):
    import hashlib
    from pathlib import Path
    from datetime import datetime, timezone
    path = Path(path or datetime.now(timezone.utc).strftime("pmr171-backup-%Y%m%d-%H%M%S.bin"))
    if path.exists():
        print(f"{path} exists: give another file name", file=sys.stderr)
        return None
    data, sectors = u.backup()
    with open(path, "xb") as f:
        f.write(data)
    print(f"backup: {path}, sectors {', '.join(map(str, sectors)) or 'none'} read, the rest 0xFF")
    print(f"sha256: {hashlib.sha256(data).hexdigest()}")
    return path


def _fw_model_sure(ask, unmarked):
    """A file with no model mark is written only after a yes, or with --unmarked."""
    if not ask:
        return True
    print(ask)
    if unmarked:
        return True
    try:
        yes = input("Is it for this radio? Type yes to write it: ").strip().lower() in ("y", "yes")
    except EOFError:
        yes = False
    if not yes:
        print("stopped: nothing was written (--unmarked skips this question)", file=sys.stderr)
    return yes


def _fw_older_sure(ask, allowed):
    """An image from before the new store, on a radio that has it: written only after a yes, or with --allow-older-image."""
    if not ask:
        return True
    print(ask)
    if allowed:
        return True
    try:
        yes = input("Write the older firmware? Type yes to write it: ").strip().lower() in ("y", "yes")
    except EOFError:
        yes = False
    if not yes:
        print("stopped: nothing was written (--allow-older-image skips this question)", file=sys.stderr)
    return yes


def _yes(question):
    try:
        return input(question).strip().lower() in ("y", "yes")
    except EOFError:
        return False


def _fw_stock_sure(u, link, a):
    """The stock firmware: what goes and what stays, the erase offered, then a yes, or --to-stock. The radio asks too."""
    from .fwupdate import stock_ask, store_here
    j, store = u.job, store_here(link.radio)
    if not j["stock"]:
        return True
    j["erase"] = a.erase_openpmr
    print(f"{a.file} is {j['stock']}, the stock firmware.")
    print(stock_ask(j["size"], j["erase"], store))
    if a.to_stock:
        return True
    if not j["erase"] and _yes("Also erase OpenPMR's channels, settings and keys? Type yes to erase them, Enter to keep them: "):
        j["erase"] = True
        print(stock_ask(j["size"], True, store))
    if _yes("Write the stock firmware? Type yes to write it: "):
        return True
    print("stopped: nothing was written (--to-stock skips this question)", file=sys.stderr)
    return False


def cmd_fw(a):
    from .fwupdate import UpdateError, UPDATER, held_sectors, reason_words
    from .oproto import UPD_STATES, CAP_UPDATE, CAP_CHS2
    u = _fw_updater(a)
    try:
        if a.fw == "backup":
            return 0 if _fw_backup(u, a.file) else 1
        if a.fw == "status":
            radio, st = u.status(a.hash)
            print(f"firmware : {radio.get('release') or '(no name)'}, serial update "
                  f"{'yes' if radio.get('caps', 0) & CAP_UPDATE else 'no (bit 28 unset)'}")
            print(f"store    : {'CHS2' if radio.get('caps', 0) & CAP_CHS2 else 'older layout (bit 30 unset)'}")
            if radio.get("release") == UPDATER and st["state"] == 0 and st["next"]:
                print(f"state    : in rescue: update it, or it tries to start in {st['next']} s (`pmr171 restart`: now)")
            else:
                print(f"state    : {UPD_STATES[st['state']]}, next 0x{st['next']:x} of 0x{st['size']:x}")
            print(f"reason   : {reason_words(st['reason']) if st['reason'] else 'none'}")
            print(f"held     : sectors {', '.join(map(str, held_sectors(st['held']))) or 'none'}")
            if a.hash:
                print(f"sha256   : {st['sha256'].hex()} (the first {a.hash} bytes)")
            return 0
        with open(a.file, "rb") as f:
            u.prepare(f.read(), a.release)
        if (a.to_stock or a.erase_openpmr) and not u.job["stock"]:
            print(f"{a.file} isn't a stock firmware file this tool knows: nothing was written", file=sys.stderr)
            return 1
        link = u.link or u.connect()
        u.check_cap(link)
        resume = u.resumable(link)
        if resume:
            print("the radio's writer holds this image: carrying on at its next offset, no backup")
        elif u.failed(link):
            print("the radio's writer stopped part-way through this image: writing it again from the start, no backup")
        elif not (_fw_model_sure(u.check_model(link), a.unmarked) and _fw_older_sure(u.check_older(link), a.allow_older_image)
                  and _fw_stock_sure(u, link, a)):
            return 1
        elif not a.no_backup and link.release != UPDATER:
            from .diag import crashed
            how = "" if a.backup else crashed(u)         # a backup asked for by name is taken
            if how:                                      # it may not run long enough for one
                print(f"the radio's last start ended in {how}: no backup, the update starts now")
            elif not _fw_backup(u, a.backup):
                return 1
        r = u.write(resume)
        if r.get("stock"):
            print(f"written: the radio restarts into {r['release']}, sha256 {r['sha256']} {r['checked']}")
            return 0
        print(f"updated: the radio runs {r['release'] or '(no name)'}, sha256 {r['sha256']} {r['checked']}")
        if not r["matches"]:
            print(f"but its release name isn't {a.release}", file=sys.stderr)
            return 1
        return 0
    except UpdateError as e:
        print(e, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("stopped: run the same command again to carry on", file=sys.stderr)
        return 130
    finally:
        u.drop()


def cmd_diag(a):
    from . import diag
    from .fwupdate import UpdateError
    u = _fw_updater(a)
    try:
        if a.cmd == "restart":
            print(f"restarted: up {diag.restart(u, save=not a.no_save) / 1000:.1f} s")
        elif a.sector:
            for n in a.sector:
                print(f"sector {n}: {diag.sector_hash(u, n)}")
        else:
            print("\n".join(diag.lines(diag.read(u), full=a.full)))
        return 0
    except UpdateError as e:
        print(e, file=sys.stderr)
        return 1
    finally:
        u.drop()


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
    force = argparse.ArgumentParser(add_help=False)
    force.add_argument("--force", action="store_true",
                       help="go on when the radio's HELLO_ACK lacks capability bit 28 (for the device runs only)")
    fw = sub.add_parser("fw", help="back up or update the firmware over the radio's own link")
    fws = fw.add_subparsers(dest="fw", required=True)
    b = fws.add_parser("backup", parents=[force], help="read the firmware's sectors into a file (blank ones as 0xFF)")
    b.add_argument("file", nargs="?", help="a new file (default pmr171-backup-<UTC time>.bin); never overwritten")
    u = fws.add_parser("update", parents=[force], help="write an image; a backup first; carries on after a lost link")
    u.add_argument("file")
    u.add_argument("--no-backup", action="store_true", help="skip the backup before writing")
    u.add_argument("--unmarked", action="store_true", help="write a file that doesn't say which model it is for, without asking")
    u.add_argument("--allow-older-image", action="store_true",
                   help="write firmware from before the settings and channels moved, on a radio that has them there, without asking")
    u.add_argument("--to-stock", action="store_true", help="write a stock firmware file without asking here (the radio still asks)")
    u.add_argument("--erase-openpmr", action="store_true",
                   help="with a stock firmware file: also erase OpenPMR's channels, settings and keys from the radio")
    u.add_argument("--backup", metavar="FILE", help="where the backup goes")
    u.add_argument("--release", help="the release name the new firmware should report")
    s = fws.add_parser("status", parents=[force], help="the update state, its reason and the held sectors")
    s.add_argument("--hash", type=int, metavar="N", help="also the SHA-256 of the first N bytes of sector 1 on")
    d = sub.add_parser("diag", help="the radio's insides: last reset and fault, last key-up, the settings store (reads only)")
    d.add_argument("--sector", type=int, choices=range(16), action="append", metavar="N",
                   help="instead, the SHA-256 of flash sector N (0-15), worked out on the radio; may be repeated")
    d.add_argument("--full", action="store_true",
                   help="every word, also this unit's calibration words and the exact transmit frequency: not for a public report")
    r = sub.add_parser("restart", help="save the settings and restart the radio (over USB or Bluetooth; refused while it transmits)")
    r.add_argument("--no-save", action="store_true", help="restart without saving: what changed since the last save is lost")
    a = ap.parse_args(argv)
    a.force = getattr(a, "force", False)
    handler = {"probe": cmd_probe, "monitor": cmd_monitor,
               "channels": cmd_channels, "get": cmd_get, "fw": cmd_fw,
               "diag": cmd_diag, "restart": cmd_diag}[a.cmd]
    try:
        return handler(a)
    except (OSError, ImportError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
