"""The stock firmware's RAM addresses that differ between its builds, in one table keyed by the version string.

Used by tools/rfswitch/rfswitch.py and tools/swd/run.py. A value of None means "not known for that
build": a user of the name stops with a message, never falls back to another build's address.
Sources: V3.7.2 is the SWD backup's app; V3.7.7 is docs/reports/stock-377.md, stock-377-4.md § 3 and
stock-377-9.md (each address with the code that uses it in both images).
  exp      the first of the eight expander cache objects, 4 bytes apart
  keymap   the key map word (V3.7.2 ts+0x5e8)
  ts       the stock's settings block
  tsoff    the ts fields run.py reads, by their V3.7.2 offset: the build's offset for each. None means
           V3.7.2's offsets as they are; on V3.7.7 the fields from ts+0x13e on are 4 lower (stock-377),
           and an offset not listed here is not known there
  spi4     the SPI4 table, 8 entries of 24 bytes
  pll      the SPI4 PLL object, 9 words
  eeprom   the RAM copy of the serial EEPROM's first 0x49a bytes (the config store's save buffer)
  flags    the six flag bytes run.py's tune row reads
  ab_saved the A/B setting's saved copy
  verstr   where the app's version string sits in flash (V3.7.2: 0x080d3ec4, offset 0xd3ec4 in the
           backup; V3.7.7: 0x081048b8, offset 0xe48b8 in FW-NEW.bin, linked at 0x08020000)
"""
import re

STOCK = {
    "V3.7.2": {"exp": 0x24000B20, "keymap": 0x2405D988, "ts": 0x2405D3A0, "tsoff": None,
               "spi4": 0x24000CA4, "pll": 0x2405D208, "eeprom": 0x2405D994,
               "flags": (0x2405E1EC, 0x2405E1ED, 0x24016F8C, 0x2400DD04, 0x2400DD0C, 0x2400DD18),
               "ab_saved": 0x30000FDD, "verstr": 0x080D3EC4},
    "V3.7.7": {
        "exp": 0x24000B24,
        "keymap": 0x2403ED84,
        "ts": 0x2403E7A0,
        "tsoff": {
            0x1D: 0x1D,
            0x1F: 0x1F,
            0x4C: 0x4C,
            0x64: 0x64,
            0xB3: 0xB3,
            0x1E6: 0x1E2,
            0x1F8: 0x1F4,
            0x24E: 0x24A,
            0x45A: 0x456,
            0x5A2: 0x59E,
            0x5BD: 0x5B9,
            0x5CF: 0x5CB,
        },
        "spi4": 0x24000CA8,
        "pll": 0x2403E608,
        "eeprom": 0x2403ED90,
        "flags": (0x2403F5EC, 0x2403F5ED, 0x240185C0, 0x2400DD24, 0x2400DD2C, 0x2400DD38),
        "ab_saved": None,
        "verstr": 0x081048B8,
    },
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


def ts_field(version, off):
    """The address of the ts field at V3.7.2's offset `off` in a build; ValueError when not known."""
    row = pick(version, "ts")
    m = row.get("tsoff")
    if m is None:
        return row["ts"] + off
    if off not in m:
        raise ValueError("stock %s: ts+0x%x not known (the table in tools/stockaddrs.py)" % (version, off))
    return row["ts"] + m[off]


def find_version(data):
    """The stock version string in an image's bytes (NUL on both sides), or None when there is
    none or the versions found differ."""
    found = set(m.group(1).decode() for m in re.finditer(rb"\x00(V3\.\d+\.\d+)\x00", data))
    return found.pop() if len(found) == 1 else None
