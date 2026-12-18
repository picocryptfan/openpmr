#!/usr/bin/env python3
"""Check calib.py on synthetic stores, then on the local backup if there is one.

  check.py [--backup PATH]   (default: $STOCK_RE_DIR/swd/dump-*/flash_2M.bin, STOCK_RE_DIR default ~/Work/pmr171-re)

The synthetic stores are built here with made-up values.  On the backup only the
magic, the size and the stock image's anchors are checked, and nothing read from the
unit's sectors is printed.  Exit 0 only when every check passes.
"""
import argparse
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import calib  # noqa: E402

fails = 0


def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print("FAIL", what)


def synth():
    b = bytearray(calib.SIZE)
    struct.pack_into("<H", b, 0, 1)
    b[0x02:0x07] = b"TEST1"
    b[0x16:0x18] = b"-9"
    b[0x19:0x1F] = b"123456"
    b[0x1F] = 5
    struct.pack_into("<H", b, 0x20, 42)
    o = calib.CH_BASE + 42 * calib.CH_SIZE
    b[o + 2] = 1
    struct.pack_into("<II", b, o + 0x18, 145500000, 145000000)
    b[o + 0x20] = 8
    struct.pack_into("<II", b, o + 0x34, 12, 13)
    b[o + 0x42] = 3
    struct.pack_into("<H", b, calib.CH_BASE + calib.CH_WORK * calib.CH_SIZE, calib.WORK_MARKER)
    struct.pack_into("<II", b, 0x1C630, 1234567, 7654321)
    b[0x1C645] = b[0x1C648] = 1
    b[0x1C64A:0x1C65A] = bytes([10, 0, 0, 2, 192, 168, 1, 10, 255, 255, 255, 0, 192, 168, 1, 1])
    struct.pack_into("<HH", b, 0x1C65A, 5000, 5001)
    b[0x1C660] = 7
    return bytes(b)


def refused(fn, reason):
    try:
        fn()
    except calib.StoreError as e:
        return str(e) == reason
    return False


def synthetic():
    b = synth()
    s = calib.decode(b)
    check(s["callsign"] == "TEST1" and s["ssid"] == "-9" and s["aprs_pass"] == "123456", "text fields")
    check(s["aprs_opt"] == 5 and s["channel"] == 42 and s["saved"] == 1, "header bytes")
    check(s["dmr_valid"] == 1 and s["dmr_id_a"] == 1234567 and s["dmr_id_b"] == 7654321, "dmr")
    check((s["remote_ip"], s["local_ip"], s["netmask"], s["gateway"]) ==
          ("10.0.0.2", "192.168.1.10", "255.255.255.0", "192.168.1.1"), "addresses")
    check(s["tcp_port"] == 5000 and s["udp_port"] == 5001 and s["fhss"] == [7, 0, 0], "ports, fhss")
    c = calib.channel(b, 42)
    check((c["dmr"], c["freq_a"], c["freq_b"], c["mode"], c["tone_tx"], c["tone_rx"], c["squelch"]) ==
          (1, 145500000, 145000000, 8, 12, 13, 3), "channel 42")
    check(calib.channel(b, calib.CH_WORK)["marker"] == calib.WORK_MARKER, "work copy marker")
    check(calib.CH_BASE + calib.CHANNELS * calib.CH_SIZE == calib.DMR_BASE, "records end at the DMR block")
    check(calib.SIZE == 0x71A4 * 4, "size is the stock's word count")
    check(refused(lambda: calib.channel(b, calib.CHANNELS), "channel out of range"), "range")
    check(refused(lambda: calib.decode(b[:-1]), "buffer shorter than the store"), "short")
    check(refused(lambda: calib.decode(b"\xff\xff" + b[2:]), "sector is erased"), "erased")
    check(refused(lambda: calib.decode(b"\x02\x00" + b[2:]), "bad magic"), "magic 2")
    check(refused(lambda: calib.decode(b"\x00\x01" + b[2:]), "bad magic"), "magic 0x100")
    flash = bytes(0x1C0000) + b + bytes(0x20000 - len(b)) + bytes(0x20000)
    check(calib.store_of(flash) == b and calib.store_of(b) == b, "store_of")


def backup(path):
    d = open(path, "rb").read()
    check(len(d) == calib.FLASH_SIZE, "backup size")
    app = d[0x20000:0x1C0000]
    lits = [struct.unpack_from("<I", app, i)[0] for i in range(0, len(app) - 3, 4)]
    check(lits.count(0x081C0000) >= 3, "stock image: sector 14 address literals")
    check(b"Flash READ EERO\0" in app and b"NOCALL     \0" in app, "stock image: store strings")
    check(b"\x47\xf2\xa4\x12" in app, "stock image: movw r2, #0x71a4 (store word count)")
    for sec in (14, 15):
        try:
            calib.decode(calib.store_of(d, sec))
            ok = True
        except calib.StoreError:
            ok = False
        check(ok, "backup sector %d: magic" % sec)
        tail = d[calib.SECTOR[sec] + calib.SIZE + 0x10:calib.SECTOR[sec] + 0x20000]
        check(tail == b"\xff" * len(tail), "backup sector %d: erased past the store" % sec)
    return "backup checked (magic, size, anchors)"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--backup")
    a = ap.parse_args()
    synthetic()
    found = [a.backup] if a.backup else sorted(glob.glob(os.path.expanduser((os.environ.get("STOCK_RE_DIR") or "~/Work/pmr171-re") + "/swd/dump-*/flash_2M.bin")))
    note = backup(found[0]) if found and os.path.exists(found[0]) else "no backup here, synthetic only"
    print("calib check: %s, %s (%d failed)" % ("ok" if not fails else "FAIL", note, fails))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
