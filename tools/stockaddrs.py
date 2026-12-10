"""The stock firmware's RAM addresses that differ between its builds, in one table keyed by the version string.

Used by tools/rfswitch/rfswitch.py and tools/swd/run.py. A value of None means "not known for that
build": a user of the name stops with a message, never falls back to another build's address.
Sources: V3.7.2 is the SWD backup's app; V3.7.7 is docs/reports/stock-377.md and stock-377-4.md § 3.
  exp      the first of the eight expander cache objects, 4 bytes apart
  keymap   the key map word (V3.7.2 ts+0x5e8)
  ts       the stock's settings block; run.py's other offsets (STOCK_BYTES, SETTINGS and the rest) are
           V3.7.2's, and on V3.7.7 the fields from ts+0x13e on are 4 lower, so run.py does not use
           V3.7.7's ts: the name is None for it here, and the rows that need it refuse
  verstr   where the app's version string sits in flash (V3.7.2: 0x080d3ec4, offset 0xd3ec4 in the
           backup; V3.7.7: 0x081048b8, offset 0xe48b8 in FW-NEW.bin, linked at 0x08020000)
"""
import re

STOCK = {
    "V3.7.2": {"exp": 0x24000B20, "keymap": 0x2405D988, "ts": 0x2405D3A0, "verstr": 0x080D3EC4},
    "V3.7.7": {"exp": 0x24000B24, "keymap": None, "ts": None, "verstr": 0x081048B8},
}


def versions():
    return ", ".join(sorted(STOCK))


def pick(version, *names):
    """The table row for a version, after checking every name in `names` is known there."""
    if version not in STOCK:
        raise ValueError("unknown stock version %r: known are %s" % (version, versions()))
    row = STOCK[version]
    missing = [n for n in names if row.get(n) is None]
    if missing:
        raise ValueError("stock %s: %s not known (the table in tools/stockaddrs.py)"
                         % (version, ", ".join(missing)))
    return row


def find_version(data):
    """The stock version string in an image's bytes (NUL on both sides), or None when there is
    none or the versions found differ."""
    found = set(m.group(1).decode() for m in re.finditer(rb"\x00(V3\.\d+\.\d+)\x00", data))
    return found.pop() if len(found) == 1 else None
