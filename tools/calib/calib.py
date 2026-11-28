#!/usr/bin/env python3
"""calib: decode the stock PMR-171 firmware's user store (flash sector 14) and print it.

  calib.py BACKUP [--sector 14|15] [--channels]

BACKUP is a 2 MB flash backup (the store is read at sector 14, offset 0x1C0000, or at
sector 15 with --sector 15) or a file that starts with the store itself.  Output goes to
stdout only; nothing is written anywhere.

Format (docs/reports/calib-format.md): one block of 0x1C690 bytes, little-endian, magic
u16 1 at offset 0, no checksum.  The factory calibration is not in this block: the stock
keeps it in UHSDR's config store on the I2C serial EEPROM.
"""
import argparse
import struct
import sys

FLASH_SIZE = 0x200000
SECTOR = {14: 0x1C0000, 15: 0x1E0000}
SIZE = 0x1C690
MAGIC = 1
CH_BASE, CH_SIZE, CHANNELS, CH_WORK, WORK_MARKER = 0x24, 0x74, 1002, 1001, 0x59
DMR_BASE, DMR_SIZE = 0x1C62C, 28


class StoreError(ValueError):
    pass


def _text(b):
    return b.split(b"\0", 1)[0].decode("latin-1")


def check_header(buf):
    if len(buf) < SIZE:
        raise StoreError("buffer shorter than the store")
    w = struct.unpack_from("<H", buf, 0)[0]
    if w == 0xFFFF:
        raise StoreError("sector is erased")
    if w != MAGIC:
        raise StoreError("bad magic")


def decode(buf):
    check_header(buf)
    u8 = lambda o: buf[o]
    u16 = lambda o: struct.unpack_from("<H", buf, o)[0]
    u32 = lambda o: struct.unpack_from("<I", buf, o)[0]
    ip = lambda o: ".".join(str(x) for x in buf[o:o + 4])
    return {
        "magic": u16(0), "callsign": _text(buf[0x02:0x16]), "ssid": _text(buf[0x16:0x19]),
        "aprs_pass": _text(buf[0x19:0x1F]), "aprs_opt": u8(0x1F), "channel": u16(0x20),
        "dmr_valid": int(u8(0x1C645) == 1), "dmr_id_a": u32(0x1C630), "dmr_id_b": u32(0x1C634),
        "dmr_raw": buf[DMR_BASE:DMR_BASE + DMR_SIZE].hex(), "saved": u8(0x1C648),
        "remote_ip": ip(0x1C64A), "local_ip": ip(0x1C64E), "netmask": ip(0x1C652),
        "gateway": ip(0x1C656), "tcp_port": u16(0x1C65A), "udp_port": u16(0x1C65C),
        "net_opt": u8(0x1C65E), "fhss": list(buf[0x1C660:0x1C663]),
    }


def channel(buf, n):
    check_header(buf)
    if not 0 <= n < CHANNELS:
        raise StoreError("channel out of range")
    o = CH_BASE + n * CH_SIZE
    marker, = struct.unpack_from("<H", buf, o)
    fa, fb = struct.unpack_from("<II", buf, o + 0x18)
    tt, tr = struct.unpack_from("<II", buf, o + 0x34)
    return {"n": n, "marker": marker, "dmr": buf[o + 2], "freq_a": fa, "freq_b": fb,
            "mode": buf[o + 0x20], "tone_tx": tt, "tone_rx": tr, "squelch": buf[o + 0x42]}


def store_of(data, sector=14):
    if len(data) == FLASH_SIZE:
        return data[SECTOR[sector]:SECTOR[sector] + SIZE]
    return data[:SIZE]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("backup")
    ap.add_argument("--sector", type=int, choices=(14, 15), default=14)
    ap.add_argument("--channels", action="store_true", help="also list records with a frequency set")
    a = ap.parse_args()
    buf = store_of(open(a.backup, "rb").read(), a.sector)
    try:
        st = decode(buf)
    except StoreError as e:
        sys.exit("refused: %s" % e)
    for k, v in st.items():
        print("%-10s %s" % (k, v))
    if a.channels:
        for n in range(CHANNELS):
            c = channel(buf, n)
            if c["freq_a"] or c["freq_b"]:
                print(" ".join("%s=%s" % kv for kv in c.items()))


if __name__ == "__main__":
    main()
