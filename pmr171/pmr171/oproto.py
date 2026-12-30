# SPDX-License-Identifier: GPL-3.0-or-later
"""The open protocol's client codec (docs/protocol.md).

Frames and their CRC, a byte-at-a-time decoder that finds frames again after
garbage, each message's payload both ways, the spectrum reducer, each link's
stream budget and the PTT keep-alive times. It mirrors firmware/oproto; both
test against firmware/oproto/vectors.json.
"""
from __future__ import annotations

import enum
import struct
import zlib

from .protocol import crc16_ccitt

SYNC = b"\xC3\x5A"
MAJOR, MINOR = 1, 6
# PONG's 1.2 tail, radio to a 1.2 client: the link's drop counts (docs/protocol.md §3)
PONG_COUNTS = ("too_big", "bad_crc", "bad_len", "idle_drops")
HEADER = 6
PAYLOAD_MAX = 1024
FRAME_MAX = PAYLOAD_MAX + HEADER + 2
CLIENT_MIN = 64
NAME_MAX = 32
MEM_NAME_MAX = 16
IDLE_MS = 500
PTT_REPEAT_MS = 250
PTT_TIMEOUT_MS = 1000
SRC_POINTS = 512
POINTS_MIN = 32
RATE_MAX = 30
BT_STREAM_BPS = 8000
SPECTRUM_HEAD = 15
MODE_MAX = 7
CHAN_MODE_MAX = 10          # the eight modes, then 8 wide FM, 9 DMR, 10 packet
CHAN_NAME_MAX = 32
CHAN_RANGES = 4
CHAN_POWERS = 8
CHAN_STEP_MAX, WATTS_MAX_DW = 30, 200             # a channel's top step; the most watts, in 0.1 W
CAP_CHANNELS = 1 << 9
CAP_FT8 = 1 << 13
CAP_PACKET = 1 << 15                              # PACKET (0x98): AX.25 frames heard
PACKET_MIN = 15                                   # two addresses and the control byte
PACKET_MAX = 328                                  # 10 addresses, control, PID, 256 info
GPS_GRID_MAX = 8
CAP_GPS = 1 << 16                                 # GPS and stream 6 (1.4)
CAP_JS8 = 1 << 17                                 # JS8_LIST, JS8_MSG, JS8_TABLE, JS8_CTL
CAP_JS8_TX = 1 << 18                              # JS8_SEND, JS8_TX
JS8_AUTO_MAX = 0x7F                               # JS8_SEND action 4: the automatic reply bits
JS8_FRAME_MAX, JS8_CALL_MAX, JS8_GRID_MAX, JS8_TEXT_MAX, JS8_OFFSET_MAX, JS8_ROW_HEAD = 12, 11, 4, 159, 5000, 10
JS8_SUBS = ("normal", "fast", "turbo", "slow")
JS8_TABLES = ("activity", "heartbeats", "inbox")
JS8_NO_CMD = 0xFF
CAP_FT8_TX = 1 << 14                              # FT8_STATION, FT8_SEND, FT8_TX (1.3)
FT8_STATION_MAX = 17                              # a callsign of up to 11, a space, a grid of 4
FT8_LINE_HEAD = 7
FT8_TEXT_MAX = 35
FT8_DAY_MS = 86400000
FT8_CLOCK_LOCAL, FT8_CLOCK_RTC, FT8_CLOCK_LINK, FT8_CLOCK_GPS = 0, 1, 2, 3   # FT8_STATE clock
FT8_CLOCKS = ("local", "rtc", "link", "gps")
FT8_OLIVIA = 8                                   # FT8_CTL mode: Olivia or Contestia (FT8_CTL takes 0, 1, 2 and 8)
FT8_LAST = 0x01                                  # FT8_LIST flags: the slot's last part
CAP_SAT = 1 << 25                                 # SAT_LIST, SAT_SET, SAT_CLEAR, SAT_CTL, SAT_STATE (1.4)
CAP_SSTV = 1 << 26                                # SSTV_ROW, SSTV_SEND, SSTV_PUT, SSTV_TX (1.4)
CAP_CRYPT = 1 << 19                               # KEY_LIST, KEY_SET, KEY_CLEAR, CRYPT_STATE
CAP_HOP = 1 << 20                                 # HOP_STATE, TIME_SET
CAP_TUNER = 1 << 23                               # TUNER_STATE
CAP_VFO = 1 << 21                                 # VFO_CTL (ctl-vfo)
CAP_NOISE = 1 << 24                               # NOISE_STATE
CAP_SCAN = 1 << 22                                # SCAN_CTL, SCAN_STATE (ctl-scan)
CAP_WEFAX = 1 << 27                               # WEFAX_LINE, WEFAX_STATE (1.4)
CAP_CHS2 = 1 << 30                                # the store is CHS2 (store-v3-2)
CAP_UPD11 = 1 << 31                               # the writer and FLASH_READ take sectors 1-11 (layout-11-2)
CAP_UPDATE = 1 << 28                              # the serial update, 0xB8-0xBF (1.5)
CAP2_TUNE = 1 << 3                                # TUNER_CTL (ctl-tune)
CAP2_DIAG = 1 << 0                                # HELLO_ACK's second word: DIAG_GET, DIAG, RESTART
STATE_ABOUT = 0x40                                # STATE flags: the watts on the TX frequency are a guess, not measured there
CAP2_IQ = 1 << 9                                  # IQ, stream 7: the receiver's I/Q
CAP2_SWEEP = 1 << 10                             # SWEEP: the radio's SWR sweep
CAP2_HAND = 1 << 8                                # STATE_SET takes "by": a person's tap or a program's set
CAP2_WSPR = 1 << 6                                # WSPR_CTL, WSPR_STATE: the radio's WSPR beacons
WSPR_TEXT_MAX = 64
CAP2_WATTS = 1 << 5                               # STATE_SET takes watts, STATE tells them, a channel has WATTS
CAP2_STORE = 1 << 4                               # the new store is in sectors 12-13, open or not, or can't be told
DIAG_START, DIAG_KEYUP, DIAG_STORE, DIAG_SECTOR = 0, 1, 2, 3   # DIAG_GET's sections
RESTART_SAVE, RESTART_UNSAVED, RESTART_NOT_SAVED = 0, 1, 2     # RESTART's how; 2 only from the radio: no restart
KEY_SLOTS, KEY_NET_MAX, KEY_ALL, KEY_MASTER = 4, 12, 255, 32
HOP_CH_MAX, HOP_RATE_MAX, HOP_TIME_MAX, CRYPT_RX_MAX = 1000, 50, 4, 6
HOP_RATES = (1, 2, 4, 5, 8, 10, 20, 25, 40, 50)   # hops a second: the divisors of 1000 up to HOP_RATE_MAX
TUNER_BANDS, TUNER_BAND_NONE, TUNER_END_MAX, TUNER_STATE_MAX = 12, 255, 20, 2
TUNER_MEM_SLOTS, TUNER_MEM_ALL, TUNER_MEM_ROW = 24, 255, 11   # TUNER_MEM (tuner-link-mem): 24 slots of 11 bytes; TUNER_MEM_CLEAR's 255 is all
TUNER_MEM_STORED, TUNER_MEM_CARRIED = 0x01, 0x02
TUNER_CLEAR_WHY = {1: "the radio is transmitting", 2: "a tune is running or starting", 3: "no tuner"}   # ERROR 7's detail for a refused TUNER_MEM_CLEAR
NOISE_FLAGS, NOISE_NR_MAX = 0x1F, 1
WEFAX_W, WEFAX_PART, WEFAX_STATE_MAX = 1809, 640, 3
SAT_SLOTS, SAT_ALL, SAT_NAME_MAX, SAT_LINE = 16, 255, 24, 69
SAT_STATE_MAX = 7
SSTV_MODES, SSTV_PART, SSTV_W, SSTV_ROWS, SSTV_STATE_MAX = 4, 160, 640, 496, 4
# settings, keys and the text queue (1.1, settings-proto)
CAP_SETTINGS, CAP_KEYS, CAP_TEXT_STATE = 1 << 10, 1 << 11, 1 << 12
LABEL_MAX = 32
MENU_KINDS = ("group", "list", "number", "on/off", "info", "action", "text")
MF_ON, MF_TX, MF_RESTART = 0x01, 0x02, 0x04      # MENU_ITEM flags
SF_NUMBER, SF_PUSHED = 0x01, 0x02                 # SETTING flags
KA_PRESS, KA_HOLD, KA_RELEASE, KA_TURN = 0, 1, 2, 3
KEYS = {**{str(d): d for d in range(10)}, "MODE": 0x10, "BAND": 0x11, "RF": 0x12, "BW": 0x13, "AF": 0x14,
        "PA": 0x15, "MENU": 0x16, "UP": 0x17, "DOWN": 0x18, "LEFT": 0x19, "RIGHT": 0x1A, "ENCODER": 0x20,
        "KNOB": 0x21}
TS_NOW, TS_CLEAR = 0x01, 0x02                     # TEXT_SEND flags
SCALE_DBM = 0x01                                  # SPECTRUM scale; 0 or absent: dB relative to full scale
CF_SKIP, CF_TX_OFF = 0x01, 0x02
DCS_INVERT = 0x8000
# CHAN_INFO's tone and DCS bitmaps index these (docs/protocol.md 1.1)
TONES = (670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188, 1230,
         1273, 1318, 1365, 1413, 1462, 1500, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
         1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2138, 2181, 2213, 2257, 2291, 2336, 2371, 2418, 2455,
         2503, 2541)
DCS = tuple(int(c, 8) for c in (
    "023 025 026 031 032 036 043 047 051 053 054 065 071 072 073 074 114 115 116 122 125 131 132 134 143 145 "
    "152 155 156 162 165 172 174 205 212 223 225 226 243 244 245 246 251 252 255 261 263 265 266 271 274 306 "
    "311 315 325 331 332 343 346 351 356 364 365 371 411 412 413 423 431 432 445 446 452 454 455 462 464 465 "
    "466 503 506 516 523 526 532 546 565 606 612 624 627 631 632 654 662 664 703 712 723 731 732 734 743 754").split())
# channel tags: tag -> (field, struct format; "s" text, "b" bytes)
TAGS = {0x01: ("rx_hz", "I"), 0x02: ("tx_hz", "I"), 0x03: ("mode", "B"), 0x04: ("rx_tone", "H"),
        0x05: ("tx_tone", "H"), 0x06: ("rx_dcs", "H"), 0x07: ("tx_dcs", "H"), 0x08: ("name", "s"),
        0x09: ("power", "B"), 0x0A: ("step_hz", "I"), 0x0B: ("offset_hz", "i"), 0x0C: ("flags", "B"),
        0x0D: ("power_step", "B"), 0x0E: ("watts_dw", "H"),   # one is what the channel is set by (docs/protocol.md)
        0x10: ("dmr_own", "I"), 0x11: ("dmr_call", "I"), 0x12: ("dmr_type", "B"), 0x13: ("dmr_cc", "B"),
        0x14: ("dmr_slot", "B"), 0x7F: ("raw", "b")}
TAG_OF = {name: t for t, (name, _) in TAGS.items()}


class T(enum.IntEnum):
    HELLO = 0x01
    HELLO_ACK = 0x02
    BYE = 0x03
    PING = 0x04
    PONG = 0x05
    ERROR = 0x06
    CONTROL = 0x10
    ACCESS = 0x11
    STATE_GET = 0x20
    STATE = 0x21
    STATE_SET = 0x22
    METERS = 0x23
    SUBSCRIBE = 0x24
    SUBSCRIBED = 0x25
    PTT = 0x30
    PTT_STATE = 0x31
    TX_STATE = 0x34      # power-limit: our TX state while keyed, at 5 Hz on the METERS stream
    SPECTRUM = 0x40
    TEXT = 0x50
    TEXT_SEND = 0x51
    MEM_GET = 0x60
    MEM = 0x61
    MEM_SET = 0x62
    CHAN_INFO_GET = 0x63
    CHAN_INFO = 0x64
    CHAN_READ = 0x65
    CHAN = 0x66
    CHAN_END = 0x67
    CHAN_SET = 0x6C
    LOG_GET = 0x68
    LOG_REC = 0x69
    LOG_END = 0x6A
    LOG_ADD = 0x6B
    AUDIO = 0x70
    KEY = 0x32
    KEY_DONE = 0x33
    TEXT_STATE = 0x52
    TEXT_STATE_GET = 0x53
    MENU_READ = 0x80
    MENU_ITEM = 0x81
    MENU_END = 0x82
    SET_GET = 0x83
    SETTING = 0x84
    SET_STEP = 0x85
    SET_VALUE = 0x86
    FT8_LIST = 0x90
    FT8_CTL = 0x91
    FT8_STATE = 0x92
    FT8_CLOCK = 0x93
    DECODE = 0x94
    FT8_STATION = 0x95
    FT8_SEND = 0x96
    FT8_TX = 0x97
    PACKET = 0x98
    GPS = 0x99
    JS8_LIST = 0x9A
    JS8_MSG = 0x9B
    JS8_TABLE = 0x9C
    JS8_CTL = 0x9D
    JS8_SEND = 0x9E
    JS8_TX = 0x9F
    KEY_LIST = 0xA0
    KEY_SET = 0xA1
    KEY_CLEAR = 0xA2
    HOP_STATE = 0xA4
    CRYPT_STATE = 0xA5
    TIME_SET = 0xA6
    TUNER_MEM = 0xA7
    VFO_CTL = 0xA3                               # ctl-vfo
    TUNER_STATE = 0xA8
    NOISE_STATE = 0xA9
    TUNER_CTL = 0xD7                             # ctl-tune
    SCAN_CTL = 0xD8                              # ctl-scan
    SCAN_STATE = 0xD9                            # ctl-scan
    WSPR_CTL = 0xDA                              # wspr-send-3
    WSPR_STATE = 0xDB
    SWEEP = 0xDD                                 # sweep-app: the SWR sweep, both ways
    IQ = 0xDC
    SAT_LIST = 0xAA
    SAT_SET = 0xAB
    SAT_CLEAR = 0xAC
    SAT_CTL = 0xAD
    SAT_STATE = 0xAE
    TUNER_MEM_CLEAR = 0xAF
    SSTV_ROW = 0xB0
    SSTV_SEND = 0xB1
    SSTV_PUT = 0xB2
    SSTV_TX = 0xB3
    WEFAX_LINE = 0xB4
    WEFAX_STATE = 0xB5
    UPDATE_BEGIN = 0xB8
    UPDATE_STATE = 0xB9
    UPDATE_CHUNK = 0xBA
    UPDATE_ACK = 0xBB
    UPDATE_END = 0xBC
    FLASH_READ = 0xBD
    FLASH_DATA = 0xBE
    UPDATE_GET = 0xBF
    DIAG_GET = 0xD0
    DIAG = 0xD1
    RESTART = 0xD2


class Err(enum.IntEnum):
    UNKNOWN_TYPE = 1
    BAD_LENGTH = 2
    BAD_VALUE = 3
    LISTEN_ONLY = 4
    HELLO_FIRST = 5
    VERSION = 6
    BUSY = 7
    WRONG_SIDE = 8
    TX_REFUSED = 9
    RX_ONLY = 14
    LINK_REFUSED = 15


class Link(enum.IntEnum):
    USB = 0
    BT = 1
    LAN = 2


class Stream(enum.IntEnum):
    STATE = 1
    METERS = 2
    SPECTRUM = 3
    TEXT = 4
    AUDIO = 5
    GPS = 6
    IQ = 7


class OprotoError(ValueError):
    def __init__(self, code: int, what: str):
        super().__init__(what)
        self.code = code


# fixed fields (struct format, names), then an optional tail: (name, kind, most, as text)
# kind "n8" / "n16": a count of that size, then that many bytes; "rest": the remainder
_LAYOUT = {
    T.HELLO: ("BBHB", ("major", "minor", "max_payload", "_n"), ("name", "n8", NAME_MAX, True)),
    T.HELLO_ACK: ("BBHBBIB", ("major", "minor", "max_payload", "model", "variant", "caps", "access"), None),
    T.BYE: ("", (), None),
    T.PING: ("I", ("token",), None),
    T.PONG: ("I", ("token",), None),
    T.ERROR: ("BBBB", ("code", "about_type", "about_seq", "detail"), None),
    T.CONTROL: ("B", ("want",), None),
    T.ACCESS: ("BB", ("access", "reason"), None),
    T.STATE_GET: ("", (), None),
    T.STATE: ("IIBBHH", ("rx_hz", "tx_hz", "mode", "flags", "filter_hz", "power_dw"), None),
    T.METERS: ("hHHHh", ("signal_dbm_x10", "fwd_dw", "swr_x100", "battery_mv", "pa_temp_x10"), None),
    T.SUBSCRIBE: ("BBH", ("stream", "rate", "points"), None),
    T.SUBSCRIBED: ("BBH", ("stream", "rate", "points"), None),
    T.PTT: ("B", ("on",), None),
    T.PTT_STATE: ("BBB", ("on", "reason", "txcheck"), None),
    T.TX_STATE: ("BBHHHHHHhHIBB", ("band", "pins", "dac1", "dac2", "factor_x1000", "fwd_dw", "rev_dw", "swr_x100",
                                   "pa_temp_x10", "supply_mv", "tx_hz", "mode", "watt_limit"), None),   # 24 bytes; pa_temp_x10 -32768: no reading
    T.SPECTRUM: ("HIIhBH", ("frame", "centre_hz", "span_hz", "floor_dbm_x10", "step_x10", "_n"),
                 ("points", "n16", SRC_POINTS, False)),
    T.TEXT: ("BB", ("source", "flags"), ("text", "rest", None, True)),
    T.TEXT_SEND: ("BB", ("target", "flags"), ("text", "rest", None, True)),
    T.MEM_GET: ("H", ("index",), None),
    T.MEM: ("HBIIBHB", ("index", "flags", "rx_hz", "tx_hz", "mode", "tone_dhz", "_n"),
            ("name", "n8", MEM_NAME_MAX, True)),
    T.MEM_SET: ("HBIIBHB", ("index", "flags", "rx_hz", "tx_hz", "mode", "tone_dhz", "_n"),
                ("name", "n8", MEM_NAME_MAX, True)),
    T.CHAN_INFO_GET: ("", (), None),
    T.CHAN_READ: ("HH", ("first", "count"), None),
    T.CHAN_END: ("H", ("next",), None),
    T.LOG_GET: ("IH", ("first", "count"), None),
    T.LOG_REC: ("I", ("number",), ("adif", "rest", None, True)),
    T.LOG_END: ("I", ("next",), None),
    T.LOG_ADD: ("", (), ("adif", "rest", None, True)),
    T.AUDIO: ("HB", ("counter", "format"), ("samples", "rest", None, False)),
    T.IQ: ("HBBI", ("counter", "format", "flags", "centre_hz"), ("body", "rest", None, False)),
    T.KEY: ("BBb", ("key", "action", "steps"), None),
    T.KEY_DONE: ("BB", ("key", "action"), None),
    T.TEXT_STATE: ("BBHH", ("target", "wpm", "queued", "room"), None),
    T.TEXT_STATE_GET: ("B", ("target",), None),
    T.MENU_READ: ("HH", ("first", "count"), None),
    T.MENU_ITEM: ("HHBBB", ("item", "parent", "kind", "flags", "_n"), ("label", "n8", LABEL_MAX, True)),
    T.MENU_END: ("H", ("next",), None),
    T.SET_GET: ("H", ("item",), None),
    T.SETTING: ("HBiiiB", ("item", "flags", "value", "min", "max", "_n"), ("text", "n8", LABEL_MAX, True)),
    T.SET_STEP: ("Hb", ("item", "steps"), None),
    T.SET_VALUE: ("Hi", ("item", "value"), None),
    T.FT8_CTL: ("B", ("mode",), None),
    T.JS8_CTL: ("Bh", ("mode", "offset_ms"), None),
    T.JS8_SEND: ("BH", ("action", "value"), ("text", "rest", JS8_TEXT_MAX, True)),
    T.JS8_TX: ("BBBBBHH", ("run", "frame", "frames", "stop", "flags", "hz", "wd_s"), ("text", "rest", JS8_TEXT_MAX, True)),
    T.FT8_STATE: ("BBI", ("mode", "clock", "utc_ms"), None),   # then u32 slice_cycles (from ft8-fixes)
    T.FT8_CLOCK: ("I", ("utc_ms",), None),
    T.FT8_STATION: ("", (), ("station", "rest", FT8_STATION_MAX, True)),
    T.FT8_SEND: ("BBH", ("action", "parity", "hz"), ("text", "rest", FT8_TEXT_MAX, True)),
    T.GPS: ("BBBiiiHHHBBI", ("fix", "flags", "sats", "lat_e7", "lon_e7", "alt_dm", "speed_dkmh", "course_dd",
                              "year", "month", "day", "utc_ms"), ("grid", "rest", GPS_GRID_MAX, True)),
    T.KEY_CLEAR: ("B", ("slot",), None),
    T.HOP_STATE: ("BBHBBQI", ("on", "rate", "n", "time", "synced", "slot", "refused"), None),
    T.CRYPT_STATE: ("BBHBHBII", ("on", "slot", "id", "last", "last_id", "last_own", "bad_tags", "replays"), None),
    T.TIME_SET: ("QH", ("utc_ms", "rtt_ms"), None),
    T.TUNER_CTL: ("B", ("action",), None),   # ctl-tune: 0 stop, 1 start
    T.TUNER_STATE: ("BBHHB", ("state", "band", "swr_x100", "readings", "end"), None),
    T.NOISE_STATE: ("BBIHH", ("flags", "nr_type", "nb_pulses", "notch_hz", "notch_bw_hz"), None),
    T.SCAN_CTL: ("BBB", ("action", "kind", "dir"), None),   # 0 stop, 1 start, 2 skip; 0 as the keys, 1 band, 2 channels; 0 up, 1 down
    T.SCAN_STATE: ("BBBBHI", ("state", "kind", "stop", "flags", "mem", "hz"), None),
    T.WSPR_CTL: ("BBBHH", ("action", "every", "hours", "dw", "tone"), None),   # 0 stop, 1 start, 2 one beacon
    T.WSPR_STATE: ("BBBBBHHHHHHHHI", ("run", "flags", "every", "hours", "stop", "dw", "gives_dw", "last_dw", "last_swr", "tone",
                                      "air_hz", "sent", "next_s", "end_s"), ("text", "rest", WSPR_TEXT_MAX, True)),
    T.WEFAX_STATE: ("BHHhH", ("state", "lpm", "ioc", "offset_dhz", "lines"), None),
    T.SAT_CLEAR: ("B", ("slot",), None),
    T.TUNER_MEM_CLEAR: ("B", ("slot",), None),
    T.SAT_CTL: ("BBIIBiii", ("action", "slot", "down_hz", "up_hz", "pos", "lat_e7", "lon_e7", "alt_dm"), None),
    T.SAT_STATE: ("BBBBHhiiiIIIIIB", ("state", "slot", "time_src", "pos_src", "az_x10", "el_x10", "rate_mms", "rx_hz",
                                      "tx_hz", "down_hz", "up_hz", "rise_s", "peak_s", "set_s", "peak_el"), None),
    T.SSTV_ROW: ("BBHH", ("pic", "mode", "row", "x0"), ("pixels", "rest", None, False)),
    T.SSTV_PUT: ("BBHH", ("pic", "mode", "row", "x0"), ("pixels", "rest", None, False)),
    T.SSTV_SEND: ("BB", ("action", "mode"), None),
    T.VFO_CTL: ("Bh", ("action", "value"), None),   # ctl-vfo
    T.SSTV_TX: ("BBHHH", ("state", "mode", "want", "row", "late"), None),
    T.FT8_TX: ("BBBBHH", ("run", "step", "stop", "parity", "hz", "wd_s"), ("text", "rest", FT8_TEXT_MAX, True)),
}

# STATE_SET: mask bit, field, format
_SET_FIELDS = ((0x01, "rx_hz", "I"), (0x02, "tx_hz", "I"), (0x04, "mode", "B"),
               (0x08, "filter_hz", "H"), (0x10, "power_dw", "H"),
               (0x20, "power_step", "B"),   # 1.6: the power step, the radio holds it to 1-25
               (0x40, "by", "B"))   # app-hand, only to a radio with CAP2_HAND: 0 a program (as without it), 1 a key or typed, 2 the dial

CONTROL_TYPES = {T.STATE_SET, T.TEXT_SEND, T.MEM_SET, T.CHAN_SET, T.LOG_ADD, T.AUDIO,
                 T.SET_STEP, T.SET_VALUE, T.KEY, T.FT8_CTL, T.FT8_CLOCK, T.JS8_CTL, T.JS8_SEND,
                 T.FT8_STATION, T.FT8_SEND, T.PACKET, T.SAT_SET, T.SAT_CLEAR, T.TUNER_MEM_CLEAR, T.SSTV_PUT,
                 T.KEY_SET, T.KEY_CLEAR, T.TIME_SET, T.VFO_CTL,
                 T.UPDATE_BEGIN, T.UPDATE_CHUNK, T.UPDATE_END, T.FLASH_READ, T.RESTART}   # and PTT on; PACKET from a client sends it


DECODE_KINDS = {1: (0, 1, 2), 2: (0, 3), 3: (4,)}   # NavTex text, start, end; DSC text, call; Hell columns
DECODE_DSC_FIELDS = 43                           # after a call's line: 8 bytes, to, from, pos (10 each), utc (4), u8 ninfo
DECODE_HELL_ROWS = 14


def _packet_check(port: int, flags: int, n: int) -> None:
    """PACKET's port, flags and frame length, in the radio's order (firmware/oproto oproto_packet_check)."""
    if port != 0 or flags & ~1:
        raise OprotoError(Err.BAD_VALUE, f"PACKET port {port} flags {flags}")
    if not PACKET_MIN <= n <= PACKET_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"PACKET frame: {n} bytes")


def _decode_check(decoder: int, kind: int, raw: bytes) -> None:
    """DECODE's decoder, kind and rest, with the radio's checks in its order (firmware/oproto oproto_decode_check)."""
    if kind not in DECODE_KINDS.get(decoder, ()):
        raise OprotoError(Err.BAD_VALUE, f"DECODE decoder {decoder} kind {kind}")
    n = len(raw)
    if kind == 1 and n != 3 or kind == 2 and n != 5:
        raise OprotoError(Err.BAD_LENGTH, f"DECODE kind {kind}: {n} bytes")
    if kind == 2 and raw[0] > 1:
        raise OprotoError(Err.BAD_VALUE, f"DECODE complete {raw[0]}")
    if kind == 3:
        if n < 1 or n < 1 + raw[0] + DECODE_DSC_FIELDS:
            raise OprotoError(Err.BAD_LENGTH, f"DECODE DSC call: {n} bytes")
        ni = raw[raw[0] + DECODE_DSC_FIELDS]
        if ni > 12:
            raise OprotoError(Err.BAD_VALUE, f"DECODE DSC info {ni}")
        if n != 1 + raw[0] + DECODE_DSC_FIELDS + ni:
            raise OprotoError(Err.BAD_LENGTH, f"DECODE DSC call: {n} bytes")
    if kind == 4 and (n < 4 + DECODE_HELL_ROWS or (n - 4) % DECODE_HELL_ROWS):
        raise OprotoError(Err.BAD_LENGTH, f"DECODE Hell columns: {n} bytes")


def _diag_decode(mtype: "T", p: bytes) -> dict:
    """DIAG_GET, DIAG and RESTART, with the radio's length and value checks (as firmware/oproto)."""
    ok = {T.DIAG_GET: len(p) == 2, T.RESTART: len(p) == 1}.get(mtype, len(p) > 2)
    if mtype == T.DIAG and ok:
        ok = len(p) == 34 if p[0] == DIAG_SECTOR else len(p) % 4 == 2 and len(p) <= 1022
    if not ok:
        raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: {len(p)} bytes")
    if mtype == T.RESTART:
        if p[0] > RESTART_NOT_SAVED:
            raise OprotoError(Err.BAD_VALUE, f"RESTART: {p[0]}")
        return {"how": p[0]}
    if p[0] > DIAG_SECTOR or p[1] > (15 if p[0] == DIAG_SECTOR else 0):
        raise OprotoError(Err.BAD_VALUE, f"{mtype.name}: section {p[0]}, {p[1]}")
    out = {"section": p[0], "arg": p[1]}
    return out if mtype == T.DIAG_GET else dict(out, data=p[2:])


SWEEP_STOP, SWEEP_START, SWEEP_ASK, SWEEP_STATE, SWEEP_POINTS = range(5)
_SWEEP_STATE = struct.Struct("<BBBBHHIIB")
_SWEEP_NAMES = ("run", "end", "flags", "id", "done", "total", "lo_hz", "hi_hz", "watts")


def _sweep_decode(p: bytes) -> dict:
    """SWEEP by its first byte, with the radio's length and value checks (as firmware/oproto)."""
    if not p:
        raise OprotoError(Err.BAD_LENGTH, "SWEEP: 0 bytes")
    if p[0] > SWEEP_POINTS:
        raise OprotoError(Err.BAD_VALUE, f"SWEEP: {p[0]}")
    if p[0] == SWEEP_STATE:
        if len(p) < 1 + _SWEEP_STATE.size:
            raise OprotoError(Err.BAD_LENGTH, f"SWEEP: {len(p)} bytes")
        out = dict(zip(_SWEEP_NAMES, _SWEEP_STATE.unpack_from(p, 1)), op=SWEEP_STATE)
        text = p[1 + _SWEEP_STATE.size:]
        if out["run"] > 2 or len(text) > 64:
            raise OprotoError(Err.BAD_VALUE, "SWEEP: state")
        return dict(out, text=text.decode("ascii", "replace"))
    if p[0] == SWEEP_POINTS:
        if not 10 <= len(p) <= 4 + 32 * 6 or (len(p) - 4) % 6:
            raise OprotoError(Err.BAD_LENGTH, f"SWEEP: {len(p)} bytes")
        return {"op": SWEEP_POINTS, "id": p[1], "first": int.from_bytes(p[2:4], "little"),
                "points": [list(x) for x in struct.iter_unpack("<IH", p[4:])]}
    return {"op": p[0]}


def _sweep_encode(f: dict) -> bytes:
    p = bytes((f["op"],))
    if f["op"] == SWEEP_STATE:
        p += _SWEEP_STATE.pack(*(f[n] for n in _SWEEP_NAMES)) + f.get("text", "").encode("ascii")
    elif f["op"] == SWEEP_POINTS:
        p += struct.pack("<BH", f["id"], f["first"]) + b"".join(struct.pack("<IH", *x) for x in f["points"])
    _sweep_decode(p)
    return p


def _diag_encode(mtype: "T", f: dict) -> bytes:
    p = bytes((f["how"],)) if mtype == T.RESTART else bytes((f["section"], f.get("arg", 0))) + bytes(f.get("data", b""))
    _diag_decode(mtype, p)
    return p


def encode_payload(mtype: int, fields: dict) -> bytes:
    if mtype in (T.DIAG_GET, T.DIAG, T.RESTART):
        return _diag_encode(T(mtype), fields)
    if mtype == T.SWEEP:
        return _sweep_encode(fields)
    if mtype == T.HELLO_ACK and "release" in fields:   # 1.3: the release name; then the second capability word
        rel = fields["release"].encode()
        if len(rel) > NAME_MAX:
            raise OprotoError(Err.BAD_VALUE, f"release: {len(rel)} bytes")
        out = encode_payload(mtype, {k: v for k, v in fields.items() if k not in ("release", "caps2")})
        return out + bytes((len(rel),)) + rel + (struct.pack("<I", fields["caps2"]) if fields.get("caps2") else b"")
    offs, tops, dws = ("rit_hz", "xit_hz"), ("step_top", "step_fm_top"), ("drive_dw", "top_dw", "trip_dw", "tune_dw")
    if mtype == T.STATE and any(k in fields for k in ("power_step", *offs, *tops, *dws)):   # 1.6: a radio in steps adds u8 power step
        rest = {k: v for k, v in fields.items() if k not in ("power_step", *offs, *tops, *dws)}
        out = encode_payload(mtype, rest)
        top = fields.get("step_top", 0)              # steps-30-fix: the step tops, after RIT and XIT
        sent = top or any(fields.get(k, 0) for k in offs)   # vfo-keep: RIT and XIT in Hz, sent when either is not 0, as the radio
        if "power_step" in fields or sent:
            out += bytes((fields.get("power_step", 0),))
        if sent:
            out += struct.pack("<hh", fields.get("rit_hz", 0), fields.get("xit_hz", 0))
        if top:
            out += bytes((top, fields.get("step_fm_top", 0)))
            for n in (4, 2):   # 0.1 W: what the power gives and the band's most; then, if known, the least for the SWR trip and an auto tune
                if any(fields.get(k, 0) for k in dws[n - 2:]):
                    out += struct.pack(f"<{n}H", *(fields.get(k, 0) for k in dws[:n]))
                    break
        return out
    """The payload of one message from its fields (names as in docs/protocol.md)."""
    mtype = T(mtype)
    if mtype in _UPD_TYPES:
        return _upd_encode(mtype, fields)
    if mtype in (T.CHAN, T.CHAN_SET):
        return struct.pack("<H", fields.get("index", 0)) + chan_tags(fields)
    if mtype == T.CHAN_INFO:
        return _info_encode(fields)
    if mtype == T.FT8_LIST:
        return _ft8_list_encode(fields)
    if mtype in _JS8_CODEC:
        return _JS8_CODEC[mtype][0](fields)
    if mtype in (T.SSTV_ROW, T.SSTV_PUT):
        _sstv_check(fields, len(fields.get("pixels", b"")))
    if mtype == T.PACKET:
        raw = bytes(fields.get("raw", b""))
        _packet_check(fields.get("port", 0), fields.get("flags", 0), len(raw))
        return bytes((fields.get("port", 0), fields.get("flags", 0))) + raw
    if mtype == T.DECODE:
        raw = bytes(fields.get("raw", b""))
        _decode_check(fields["decoder"], fields["kind"], raw)
        return bytes((fields["decoder"], fields["kind"])) + raw
    if mtype == T.STATE_SET:
        mask, out = 0, b""
        for bit, name, fmt in _SET_FIELDS:
            if name in fields:
                mask |= bit
                out += struct.pack("<" + fmt, fields[name])
        return bytes((mask,)) + out
    fmt, names, tail = _LAYOUT[mtype]
    data = b""
    if tail:
        tname, kind, most, as_text = tail
        data = fields.get(tname, "" if as_text else b"")
        data = data.encode("utf-8") if as_text else bytes(data)
        if most is not None and len(data) > most:
            raise OprotoError(Err.BAD_VALUE, f"{tname}: {len(data)} bytes, at most {most}")
    vals = [len(data) if n == "_n" else fields.get(n, 0) for n in names]
    out = struct.pack("<" + fmt, *vals) + data
    if mtype == T.SPECTRUM and fields.get("scale"):
        out += bytes((fields["scale"],))
    if mtype == T.FT8_STATE:
        out += struct.pack("<I", fields.get("slice_cycles", 0))
    if mtype == T.TEXT_STATE and "stops" in fields:     # CW: the radio's count of stops
        out += bytes((fields["stops"] & 0xFF,))
    if mtype == T.PONG and "too_big" in fields:
        out += struct.pack("<4I", *(fields.get(n, 0) for n in PONG_COUNTS))
    if len(out) > PAYLOAD_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"payload of {len(out)} bytes")
    return out


def decode_payload(mtype: int, p: bytes) -> dict:
    if mtype in (T.DIAG_GET, T.DIAG, T.RESTART):
        return _diag_decode(T(mtype), bytes(p))
    if mtype == T.SWEEP:
        return _sweep_decode(bytes(p))
    if mtype == T.HELLO_ACK and len(p) > 11:   # 1.3: the release name; then the second capability word; the rest ignored
        end = 12 + p[11]
        if p[11] > NAME_MAX or end > len(p):
            raise OprotoError(Err.BAD_VALUE if p[11] > NAME_MAX else Err.BAD_LENGTH, f"release: {p[11]}")
        out = decode_payload(mtype, p[:11])
        out["release"] = bytes(p[12:end]).decode("utf-8", "replace")
        if len(p) >= end + 4:
            out["caps2"] = struct.unpack_from("<I", p, end)[0]
        return out
    if mtype == T.STATE and len(p) > 14:   # 1.6: then u8 power step; vfo-keep: then i16 RIT, i16 XIT (Hz); the rest ignored
        out = decode_payload(mtype, p[:14])
        out["power_step"] = p[14]
        if len(p) >= 19:
            out["rit_hz"], out["xit_hz"] = struct.unpack("<hh", p[15:19])
        if len(p) >= 21:
            out["step_top"], out["step_fm_top"] = p[19], p[20]
        if len(p) >= 25:
            out["drive_dw"], out["top_dw"] = struct.unpack("<HH", p[21:25])
        if len(p) >= 29:
            out["trip_dw"], out["tune_dw"] = struct.unpack("<HH", p[25:29])
        if len(p) >= 31:
            out["held"], out["held_c"] = struct.unpack("<Bb", p[29:31])   # full-power: why the power is under what is set
        return out
    """The fields of one message; OprotoError with the radio's error code when it can't be read."""
    try:
        mtype = T(mtype)
    except ValueError:
        raise OprotoError(Err.UNKNOWN_TYPE, f"type 0x{mtype:02x}") from None
    p = bytes(p)
    if mtype in _UPD_TYPES:
        return _upd_decode(mtype, p)
    if mtype in (T.CHAN, T.CHAN_SET):
        if len(p) < 2:
            raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: no index")
        return {"index": struct.unpack_from("<H", p)[0], **chan_parse(p[2:], mtype == T.CHAN_SET)}
    if mtype == T.CHAN_INFO:
        return _info_decode(p)
    if mtype == T.FT8_LIST:
        return _ft8_list_decode(p)
    if mtype in _JS8_CODEC:
        return _JS8_CODEC[mtype][1](p)
    if mtype == T.PACKET:
        if len(p) < 2:
            raise OprotoError(Err.BAD_LENGTH, f"PACKET: {len(p)} bytes, needs 2")
        _packet_check(p[0], p[1], len(p) - 2)
        return {"port": p[0], "flags": p[1], "raw": p[2:]}
    if mtype == T.DECODE:
        if len(p) < 2:
            raise OprotoError(Err.BAD_LENGTH, f"DECODE: {len(p)} bytes, needs 2")
        _decode_check(p[0], p[1], p[2:])
        return {"decoder": p[0], "kind": p[1], "raw": p[2:]}
    if mtype == T.STATE_SET:
        if not p:
            raise OprotoError(Err.BAD_LENGTH, "STATE_SET: empty")
        mask, i, out = p[0], 1, {"mask": p[0]}
        if mask & ~0x7F:
            raise OprotoError(Err.BAD_VALUE, f"STATE_SET mask 0x{mask:02x}")
        for bit, name, fmt in _SET_FIELDS:
            if mask & bit:
                size = struct.calcsize("<" + fmt)
                if i + size > len(p):
                    raise OprotoError(Err.BAD_LENGTH, f"STATE_SET: no {name}")
                out[name] = struct.unpack_from("<" + fmt, p, i)[0]
                i += size
        if out.get("mode", 0) > MODE_MAX:
            raise OprotoError(Err.BAD_VALUE, f"mode {out['mode']}")
        if out.get("by", 0) > 2:
            raise OprotoError(Err.BAD_VALUE, f"by {out['by']}")
        return out
    fmt, names, tail = _LAYOUT[mtype]
    size = struct.calcsize("<" + fmt)
    if mtype in (T.SSTV_ROW, T.SSTV_PUT) and len(p) >= size:
        _sstv_check(dict(zip(names, struct.unpack_from("<" + fmt, p, 0))), len(p) - size)
    if len(p) < size:
        raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: {len(p)} bytes, needs {size}")
    vals = struct.unpack_from("<" + fmt, p, 0)
    out = {n: v for n, v in zip(names, vals) if n != "_n"}
    _check_values(mtype, out)
    if tail:
        tname, kind, most, as_text = tail
        if kind == "rest":
            data = p[size:]
            if most is not None and len(data) > most:
                raise OprotoError(Err.BAD_VALUE, f"{tname}: {len(data)} bytes, at most {most}")
        else:
            n = vals[names.index("_n")]
            if n > most:
                raise OprotoError(Err.BAD_VALUE, f"{tname}: {n}, at most {most}")
            if size + n > len(p):
                raise OprotoError(Err.BAD_LENGTH, f"{tname}: {n} bytes, {len(p) - size} there")
            data = p[size:size + n]
        out[tname] = data.decode("utf-8", "replace") if as_text else data
        if mtype == T.SPECTRUM and len(p) > size + len(data):
            out["scale"] = p[size + len(data)]
    if mtype == T.FT8_STATE and len(p) > size:          # absent from a radio before ft8-fixes
        if len(p) < size + 4:
            raise OprotoError(Err.BAD_LENGTH, f"FT8_STATE: {len(p)} bytes")
        out["slice_cycles"] = struct.unpack_from("<I", p, size)[0]
    if mtype == T.TEXT_STATE and len(p) > size:         # absent from a radio that doesn't count its stops
        out["stops"] = p[size]
    if mtype == T.PONG and len(p) > size:               # 1.2: the drop counts, all four or none
        if len(p) < size + 16:
            raise OprotoError(Err.BAD_LENGTH, f"PONG: {len(p)} bytes, {size} or {size + 16}")
        out.update(zip(PONG_COUNTS, struct.unpack_from("<4I", p, size)))
    return out


def _check_values(mtype: T, f: dict) -> None:
    """Value checks the radio makes on what a client sends (as firmware/oproto does)."""
    bad = ((mtype == T.HELLO and f["max_payload"] < CLIENT_MIN)
           or (mtype == T.CONTROL and f["want"] > 1)
           or (mtype == T.SUBSCRIBE and not Stream.STATE <= f["stream"] <= max(Stream))
           or (mtype == T.PTT and f["on"] > 1)
           or (mtype == T.FT8_SEND and (f["action"] > 3 or f["parity"] > 1))
           or (mtype == T.TEXT_SEND and not 1 <= f["target"] <= 5)
           or (mtype == T.MEM_SET and f["mode"] > MODE_MAX)
           or (mtype == T.CHAN_READ and f["count"] == 0)
           or (mtype == T.AUDIO and f["format"] not in (1, 2))
           or (mtype == T.MENU_READ and f["count"] == 0)
           or (mtype == T.MENU_ITEM and f["kind"] >= len(MENU_KINDS))
           or (mtype == T.SET_STEP and f["steps"] == 0)
           or (mtype == T.KEY and (f["action"] > KA_TURN or (f["action"] == KA_TURN and f["steps"] == 0)))
           or (mtype == T.TEXT_STATE_GET and not 1 <= f["target"] <= 5)
           or (mtype == T.FT8_CTL and f["mode"] > 2 and f["mode"] != FT8_OLIVIA)
           or (mtype == T.JS8_SEND and (f["action"] > 4 or (f["action"] == 4 and f["value"] > JS8_AUTO_MAX)))
           or (mtype == T.JS8_CTL and (f["mode"] > len(JS8_SUBS) or abs(f["offset_ms"]) > JS8_OFFSET_MAX))
           or (mtype == T.FT8_CLOCK and f["utc_ms"] >= FT8_DAY_MS)
           or (mtype == T.KEY_CLEAR and f["slot"] >= KEY_SLOTS and f["slot"] != KEY_ALL)
           or (mtype == T.HOP_STATE and (f["on"] > 1 or f["synced"] > 1 or f["time"] > HOP_TIME_MAX
                                         or f["rate"] not in HOP_RATES or f["n"] > HOP_CH_MAX))
           or (mtype == T.CRYPT_STATE and (f["on"] > 1 or f["slot"] >= KEY_SLOTS or f["last"] > CRYPT_RX_MAX))
           or (mtype == T.TUNER_STATE and (f["state"] > TUNER_STATE_MAX or f["end"] > TUNER_END_MAX
                                           or (f["band"] >= TUNER_BANDS and f["band"] != TUNER_BAND_NONE)))
           or (mtype == T.NOISE_STATE and (f["flags"] & ~NOISE_FLAGS or f["nr_type"] > NOISE_NR_MAX))
           or (mtype == T.TUNER_CTL and f["action"] > 1)
           or (mtype == T.SCAN_CTL and (f["action"] > 2 or f["kind"] > 2 or f["dir"] > 1))
           or (mtype == T.WSPR_CTL and (f["action"] > 2 or (f["action"] == 1 and f["every"] not in (2, 3, 5, 10))
                or (f["action"] and (f["hours"] not in (1, 2, 4, 8, 24) or f["dw"] not in (2, 5, 10, 20, 50)
                                     or (f["tone"] and not 1410 <= f["tone"] <= 1590)))))
           or (mtype == T.WSPR_STATE and f["run"] > 3) or (mtype == T.IQ and f["format"] != 1)
           or (mtype == T.SCAN_STATE and (f["state"] > 2 or f["kind"] > 1 or f["stop"] > 4 or f["flags"] & ~1))
           or (mtype == T.WEFAX_STATE and f["state"] > WEFAX_STATE_MAX)
           or (mtype == T.SAT_CLEAR and f["slot"] >= SAT_SLOTS and f["slot"] != SAT_ALL)
           or (mtype == T.TUNER_MEM_CLEAR and f["slot"] >= TUNER_MEM_SLOTS and f["slot"] != TUNER_MEM_ALL)
           or (mtype == T.SAT_CTL and (f["action"] > 1 or f["pos"] > 1
                                       or (f["action"] == 1 and (f["slot"] >= SAT_SLOTS or f["down_hz"] == 0))
                                       or (f["pos"] and (abs(f["lat_e7"]) > 900000000 or abs(f["lon_e7"]) > 1800000000))))
           or (mtype == T.SAT_STATE and (f["state"] > SAT_STATE_MAX or f["time_src"] > 2 or f["pos_src"] > 2
                                         or f["az_x10"] >= 3600 or abs(f["el_x10"]) > 900 or f["peak_el"] > 90))
           or (mtype == T.SSTV_SEND and (f["action"] > 1 or (f["action"] and f["mode"] >= SSTV_MODES)))
           or (mtype == T.VFO_CTL and vfo_ctl_bad(f["action"], f["value"]))
           or (mtype == T.SSTV_TX and (f["state"] > SSTV_STATE_MAX or f["mode"] >= SSTV_MODES)))
    if bad:
        raise OprotoError(Err.BAD_VALUE, f"{mtype.name}: {f}")


def _ft8_list_encode(f: dict) -> bytes:
    """FT8_LIST: u16 slot, u8 mode, u8 flags, u8 n, then n lines (s8 snr, s16 dt_cs, u16 hz, u8 kind, u8 m, text[m]);
    text over 35 bytes is cut, as the radio cuts it."""
    lines = f.get("lines", [])
    out = struct.pack("<HBBB", f.get("slot", 0), f.get("mode", 0), f.get("flags", 0), len(lines))
    for ln in lines:
        text = ln.get("text", "").encode("utf-8")[:FT8_TEXT_MAX]
        out += struct.pack("<bhHBB", ln.get("snr", 0), ln.get("dt_cs", 0), ln.get("hz", 0), ln.get("kind", 0), len(text)) + text
    if len(out) > PAYLOAD_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"payload of {len(out)} bytes")
    return out


def _ft8_list_decode(p: bytes) -> dict:
    """FT8_LIST, with the radio's checks in its order: the fixed part, the mode, then each line."""
    if len(p) < 5:
        raise OprotoError(Err.BAD_LENGTH, f"FT8_LIST: {len(p)} bytes, needs 5")
    slot, mode, flags, n = struct.unpack_from("<HBBB", p)
    if not 1 <= mode <= 2:
        raise OprotoError(Err.BAD_VALUE, f"FT8_LIST mode {mode}")
    at, lines = 5, []
    for _ in range(n):
        if len(p) - at < FT8_LINE_HEAD or p[at + 6] > FT8_TEXT_MAX or len(p) - at < FT8_LINE_HEAD + p[at + 6]:
            raise OprotoError(Err.BAD_LENGTH, f"FT8_LIST: line {len(lines)}")
        snr, dt, hz, kind, m = struct.unpack_from("<bhHBB", p, at)
        lines.append({"snr": snr, "dt_cs": dt, "hz": hz, "kind": kind,
                      "text": p[at + FT8_LINE_HEAD:at + FT8_LINE_HEAD + m].decode("utf-8", "replace")})
        at += FT8_LINE_HEAD + m
    if at != len(p):
        raise OprotoError(Err.BAD_LENGTH, f"FT8_LIST: {len(p) - at} bytes past the lines")
    return {"slot": slot, "mode": mode, "flags": flags, "lines": lines}


def chan_tags(fields: dict) -> bytes:
    """A channel's tags in tag order, then the tags it kept and doesn't know ("extra", as received)."""
    out = b""
    for t, (name, fmt) in TAGS.items():
        if name not in fields:
            continue
        v = fields[name]
        v = v.encode("ascii") if fmt == "s" else bytes(v) if fmt == "b" else struct.pack("<" + fmt, v)
        if len(v) > 255 or (fmt == "b" and not v):
            raise OprotoError(Err.BAD_LENGTH, f"{name}: {len(v)} bytes")
        out += bytes((t, len(v))) + v
    return out + bytes(fields.get("extra", b""))


def chan_parse(p: bytes, values: bool = True) -> dict:
    """Tags as fields; unknown tags kept whole in "extra". values: the checks the radio makes on a CHAN_SET."""
    out, extra, i = {}, b"", 0
    while i < len(p):
        if i + 2 > len(p) or i + 2 + p[i + 1] > len(p):
            raise OprotoError(Err.BAD_LENGTH, f"tag at {i} runs past the end")
        t, n = p[i], p[i + 1]
        v = p[i + 2:i + 2 + n]
        if t not in TAGS:
            extra += p[i:i + 2 + n]
        else:
            name, fmt = TAGS[t]
            if fmt in "sb":
                if fmt == "b" and not n:
                    raise OprotoError(Err.BAD_LENGTH, "raw: empty")
            elif n != struct.calcsize("<" + fmt):
                raise OprotoError(Err.BAD_LENGTH, f"{name}: {n} bytes")
            if values and name in out:
                raise OprotoError(Err.BAD_VALUE, f"{name} twice")
            out[name] = v.decode("latin-1") if fmt == "s" else v if fmt == "b" else struct.unpack("<" + fmt, v)[0]
        i += 2 + n
    if extra:
        out["extra"] = extra
    if values:
        name = out.get("name", "")
        bad = (out.get("mode", 0) > CHAN_MODE_MAX or len(name) > CHAN_NAME_MAX
               or any(not 0x20 <= ord(c) <= 0x7E for c in name)
               or out.get("power_step", 0) > CHAN_STEP_MAX or out.get("watts_dw", 0) > WATTS_MAX_DW
               or out.get("rx_dcs", 0) & 0x7E00 or out.get("tx_dcs", 0) & 0x7E00
               or out.get("flags", 0) & ~(CF_SKIP | CF_TX_OFF) or out.get("dmr_type", 0) > 2
               or out.get("dmr_cc", 0) > 15 or ("dmr_slot" in out and out["dmr_slot"] not in (1, 2)))
        if bad:
            raise OprotoError(Err.BAD_VALUE, f"CHAN_SET: {out}")
    return out


def _info_encode(f: dict) -> bytes:
    ranges, power = f.get("ranges", []), f.get("power_dw", [])
    if len(ranges) > CHAN_RANGES or len(power) > CHAN_POWERS:
        raise OprotoError(Err.BAD_VALUE, "CHAN_INFO: too many ranges or power levels")
    out = struct.pack("<HBBI", f.get("count", 0), f.get("name_len", 0), f.get("raw_len", 0), f.get("fields", 0))
    out += bytes(f.get("tones", bytes(7))).ljust(7, b"\0")[:7] + bytes(f.get("dcs", bytes(13))).ljust(13, b"\0")[:13]
    out += bytes((len(ranges),)) + b"".join(struct.pack("<II", lo, hi) for lo, hi in ranges)
    return out + bytes((len(power),)) + b"".join(struct.pack("<H", w) for w in power)


def _info_decode(p: bytes) -> dict:
    try:
        count, name_len, raw_len, fields = struct.unpack_from("<HBBI", p)
        f = {"count": count, "name_len": name_len, "raw_len": raw_len, "fields": fields,
             "tones": p[8:15], "dcs": p[15:28]}
        n, i = p[28], 29
        if n > CHAN_RANGES:
            raise OprotoError(Err.BAD_VALUE, f"CHAN_INFO: {n} ranges")
        f["ranges"] = [list(struct.unpack_from("<II", p, i + 8 * k)) for k in range(n)]
        i += 8 * n
        n = p[i]
        if n > CHAN_POWERS:
            raise OprotoError(Err.BAD_VALUE, f"CHAN_INFO: {n} power levels")
        f["power_dw"] = list(struct.unpack_from("<" + "H" * n, p, i + 1))
        return f
    except (struct.error, IndexError):
        raise OprotoError(Err.BAD_LENGTH, f"CHAN_INFO: {len(p)} bytes") from None


def bitmap(indexes, nbytes: int) -> bytes:
    """CHAN_INFO's tone or DCS bitmap from table indexes."""
    b = bytearray(nbytes)
    for i in indexes:
        b[i // 8] |= 1 << (i % 8)
    return bytes(b)


def frame(mtype: int, seq: int, payload: bytes = b"") -> bytes:
    if len(payload) > PAYLOAD_MAX:
        raise OprotoError(Err.BAD_LENGTH, f"payload of {len(payload)} bytes")
    body = struct.pack("<HBB", len(payload), mtype, seq & 0xFF) + payload
    return SYNC + body + struct.pack("<H", crc16_ccitt(body))


# VFO_CTL's actions: A/B, VFO A, VFO B, A=B, split (0 off, 1 on), RIT and XIT (Hz, +-1200, nearest 20, 0 off)
VFO_SWAP, VFO_A, VFO_B, VFO_COPY, VFO_SPLIT, VFO_RIT, VFO_XIT = range(7)
VFO_OFFSET_MAX = 1200


def vfo_ctl_bad(action: int, value: int) -> bool:
    """VFO_CTL's value checks, as firmware/oproto's oproto_vfo_ctl_check."""
    return (action > VFO_XIT or (action == VFO_SPLIT and value not in (0, 1))
            or (action in (VFO_RIT, VFO_XIT) and abs(value) > VFO_OFFSET_MAX))


def encode(mtype: int, seq: int, fields: dict | None = None) -> bytes:
    """One whole frame."""
    return frame(mtype, seq, encode_payload(mtype, fields or {}))


def needs_control(mtype: int, fields: dict) -> bool:
    if mtype == T.SWEEP:   # sweep-app: only a start needs it
        return fields.get("op") == SWEEP_START
    if mtype in (T.SAT_CTL, T.SSTV_SEND, T.SCAN_CTL, T.TUNER_CTL, T.WSPR_CTL):   # a stop needs no control
        return fields.get("action", 0) != 0
    return mtype in CONTROL_TYPES or (mtype == T.PTT and fields.get("on", 0) != 0)


class Decoder:
    """Bytes in, (type, seq, payload) out, one byte at a time, as the radio's decoder."""

    def __init__(self):
        self.buf = bytearray()
        self.last_ms = 0
        self.frames = self.bad_crc = self.bad_len = self.skipped = self.idle_drops = 0

    def _check(self):
        b = self.buf
        if not b:
            return "need", 0
        if b[0] != SYNC[0] or (len(b) >= 2 and b[1] != SYNC[1]):
            return "sync", 0
        if len(b) < 4:
            return "need", 0
        n = b[2] | b[3] << 8
        if n > PAYLOAD_MAX:
            return "len", 0
        total = n + HEADER + 2
        if len(b) < total:
            return "need", 0
        if crc16_ccitt(bytes(b[2:HEADER + n])) != (b[HEADER + n] | b[HEADER + n + 1] << 8):
            return "crc", 0
        return "frame", total

    def feed(self, data: bytes, now_ms: int = 0) -> list:
        out = []
        for byte in data:
            if self.buf and now_ms - self.last_ms >= IDLE_MS:
                self.buf.clear()
                self.idle_drops += 1
            self.last_ms = now_ms
            if not self.buf and byte != SYNC[0]:
                self.skipped += 1
                continue
            self.buf.append(byte)
            while True:
                what, total = self._check()
                if what == "need":
                    break
                if what == "frame":
                    b = self.buf
                    out.append((b[4], b[5], bytes(b[HEADER:total - 2])))
                    self.frames += 1
                    del self.buf[:total]
                    continue
                self.bad_len += what == "len"
                self.bad_crc += what == "crc"
                i = 1
                while i < len(self.buf) and self.buf[i] != SYNC[0]:
                    i += 1
                self.skipped += i
                del self.buf[:i]
        return out

    def busy(self, now_ms: int) -> bool:
        return bool(self.buf) and now_ms - self.last_ms < IDLE_MS


def reduce_points(points: bytes, n_out: int) -> bytes:
    """The largest of each run of source points, as the radio reduces 512 to n_out."""
    n_in = len(points)
    if not POINTS_MIN <= n_out <= min(n_in, SRC_POINTS):
        raise OprotoError(Err.BAD_VALUE, f"{n_out} points from {n_in}")
    return bytes(max(points[i * n_in // n_out:(i + 1) * n_in // n_out]) for i in range(n_out))


def stream_clamp(link: int, stream: int, rate: int, points: int) -> tuple:
    """(rate, points) as the radio will serve a SUBSCRIBE on this link."""
    rate = min(rate, RATE_MAX)
    if stream != Stream.SPECTRUM:
        return rate, 0
    points = max(POINTS_MIN, min(points, SRC_POINTS))
    if link == Link.BT:
        rate = min(rate, BT_STREAM_BPS // (points + SPECTRUM_HEAD + HEADER + 2))
    return rate, points


def ptt_repeat_due(last_sent_ms: int, now_ms: int) -> bool:
    """While keyed, the client sends PTT on again when this is true."""
    return now_ms - last_sent_ms >= PTT_REPEAT_MS


def ptt_lapsed(last_ms: int, now_ms: int) -> bool:
    """The radio unkeys a link whose last PTT on is this old."""
    return now_ms - last_ms >= PTT_TIMEOUT_MS


def _bad(code, what):
    raise OprotoError(code, what)


def _js8_text(f: dict, key: str, most: int) -> bytes:
    b = f.get(key, "").encode("utf-8")
    if len(b) > most:
        _bad(Err.BAD_VALUE, f"{key}: {len(b)} bytes, at most {most}")
    return b


def _js8_list_encode(f: dict) -> bytes:
    """JS8_LIST: FT8_LIST's form, the mode byte the submode (0-3), each line's kind the frame bits, text up to 12."""
    lines = f.get("lines", [])
    out = struct.pack("<HBBB", f.get("slot", 0), f.get("sub", 0), f.get("flags", 0), len(lines))
    for ln in lines:
        text = ln.get("text", "").encode("utf-8")[:JS8_FRAME_MAX]
        out += struct.pack("<bhHBB", ln.get("snr", 0), ln.get("dt_cs", 0), ln.get("hz", 0), ln.get("bits", 0), len(text)) + text
    if len(out) > PAYLOAD_MAX:
        _bad(Err.BAD_LENGTH, f"payload of {len(out)} bytes")
    return out


def _js8_list_decode(p: bytes) -> dict:
    if len(p) < 5:
        _bad(Err.BAD_LENGTH, f"JS8_LIST: {len(p)} bytes, needs 5")
    slot, sub, flags, n = struct.unpack_from("<HBBB", p)
    if sub >= len(JS8_SUBS):
        _bad(Err.BAD_VALUE, f"JS8_LIST submode {sub}")
    at, lines = 5, []
    for _ in range(n):
        if len(p) - at < FT8_LINE_HEAD or p[at + 6] > JS8_FRAME_MAX or len(p) - at < FT8_LINE_HEAD + p[at + 6]:
            _bad(Err.BAD_LENGTH, f"JS8_LIST: line {len(lines)}")
        snr, dt, hz, bits, m = struct.unpack_from("<bhHBB", p, at)
        lines.append({"snr": snr, "dt_cs": dt, "hz": hz, "bits": bits,
                      "text": p[at + FT8_LINE_HEAD:at + FT8_LINE_HEAD + m].decode("utf-8", "replace")})
        at += FT8_LINE_HEAD + m
    if at != len(p):
        _bad(Err.BAD_LENGTH, f"JS8_LIST: {len(p) - at} bytes past the lines")
    return {"slot": slot, "sub": sub, "flags": flags, "lines": lines}


_JS8_MSG_HEAD = "<BBbHHBh"   # sub, flags, snr, hz, slot, cmd, num


def _js8_msg_encode(f: dict) -> bytes:
    """JS8_MSG: the fixed part, then from, to and grid (u8 n, then n bytes each), then the text to the end."""
    fr, to = _js8_text(f, "from", JS8_CALL_MAX), _js8_text(f, "to", JS8_CALL_MAX)
    gr, tx = _js8_text(f, "grid", JS8_GRID_MAX), _js8_text(f, "text", JS8_TEXT_MAX)
    head = struct.pack(_JS8_MSG_HEAD, *(f.get(k, 0) for k in ("sub", "flags", "snr", "hz", "slot", "cmd", "num")))
    return head + bytes((len(fr),)) + fr + bytes((len(to),)) + to + bytes((len(gr),)) + gr + tx


def _js8_msg_decode(p: bytes) -> dict:
    if len(p) < 10:
        _bad(Err.BAD_LENGTH, f"JS8_MSG: {len(p)} bytes, needs 10")
    f = dict(zip(("sub", "flags", "snr", "hz", "slot", "cmd", "num"), struct.unpack_from(_JS8_MSG_HEAD, p)))
    at = 10
    for key in ("from", "to", "grid"):
        if at >= len(p) or len(p) < at + 1 + p[at]:
            _bad(Err.BAD_LENGTH, f"JS8_MSG: {key}")
        f[key] = p[at + 1:at + 1 + p[at]]
        at += 1 + p[at]
    f["text"] = p[at:]
    if (f["sub"] >= len(JS8_SUBS) or len(f["from"]) > JS8_CALL_MAX or len(f["to"]) > JS8_CALL_MAX
            or len(f["grid"]) > JS8_GRID_MAX or len(f["text"]) > JS8_TEXT_MAX):
        _bad(Err.BAD_VALUE, "JS8_MSG: a field")
    for key in ("from", "to", "grid", "text"):
        f[key] = f[key].decode("utf-8", "replace")
    return f


def _js8_table_encode(f: dict) -> bytes:
    """JS8_TABLE: a client's u8 table asks; the radio's u8 table, u8 flags, u8 n, then n rows
    (u8 cmd, u8 flags, s8 snr, u16 hz, u32 age_s, u8 a, call[a], u8 b, text[b])."""
    if f.get("ask"):
        return bytes((f.get("table", 0),))
    rows = f.get("rows", [])
    out = bytes((f.get("table", 0), f.get("flags", 0), len(rows)))
    for r in rows:
        call, text = _js8_text(r, "call", JS8_CALL_MAX), _js8_text(r, "text", JS8_TEXT_MAX)
        out += struct.pack("<BBbHIB", r.get("cmd", JS8_NO_CMD), r.get("flags", 0), r.get("snr", 0), r.get("hz", 0),
                           r.get("age_s", 0), len(call)) + call + bytes((len(text),)) + text
    if len(out) > PAYLOAD_MAX:
        _bad(Err.BAD_LENGTH, f"payload of {len(out)} bytes")
    return out


def _js8_table_decode(p: bytes) -> dict:
    if len(p) in (0, 2):
        _bad(Err.BAD_LENGTH, f"JS8_TABLE: {len(p)} bytes")
    if len(p) == 1:
        if p[0] >= len(JS8_TABLES):
            _bad(Err.BAD_VALUE, f"JS8_TABLE {p[0]}")
        return {"table": p[0], "ask": True}
    table, flags, n = p[0], p[1], p[2]
    at, rows = 3, []
    for _ in range(n):
        left = len(p) - at
        if left < JS8_ROW_HEAD + 1 or p[at + 9] > JS8_CALL_MAX or left < JS8_ROW_HEAD + 1 + p[at + 9]:
            _bad(Err.BAD_LENGTH, f"JS8_TABLE: row {len(rows)}")
        nc = p[at + 9]
        nt = p[at + JS8_ROW_HEAD + nc]
        if nt > JS8_TEXT_MAX or left < JS8_ROW_HEAD + 1 + nc + nt:
            _bad(Err.BAD_LENGTH, f"JS8_TABLE: row {len(rows)}")
        cmd, fl, snr, hz, age = struct.unpack_from("<BBbHI", p, at)
        c0 = at + JS8_ROW_HEAD
        rows.append({"cmd": cmd, "flags": fl, "snr": snr, "hz": hz, "age_s": age,
                     "call": p[c0:c0 + nc].decode("utf-8", "replace"),
                     "text": p[c0 + nc + 1:c0 + nc + 1 + nt].decode("utf-8", "replace")})
        at += JS8_ROW_HEAD + 1 + nc + nt
    if at != len(p):
        _bad(Err.BAD_LENGTH, f"JS8_TABLE: {len(p) - at} bytes past the rows")
    if table >= len(JS8_TABLES):
        _bad(Err.BAD_VALUE, f"JS8_TABLE {table}")
    return {"table": table, "ask": False, "flags": flags, "rows": rows}


_JS8_CODEC = {T.JS8_LIST: (_js8_list_encode, _js8_list_decode), T.JS8_MSG: (_js8_msg_encode, _js8_msg_decode),
              T.JS8_TABLE: (_js8_table_encode, _js8_table_decode)}


def _sstv_check(f: dict, nbytes: int) -> None:
    """SSTV_ROW and SSTV_PUT: 1 to 160 RGB565 pixels, a known mode, a row and a part inside the picture."""
    if nbytes == 0 or nbytes & 1 or nbytes // 2 > SSTV_PART:
        _bad(Err.BAD_LENGTH, f"SSTV row: {nbytes} bytes of pixels")
    if f.get("mode", 0) >= SSTV_MODES or f.get("row", 0) >= SSTV_ROWS or f.get("x0", 0) + nbytes // 2 > SSTV_W:
        _bad(Err.BAD_VALUE, f"SSTV row: {f}")


def _sat_list_encode(f: dict) -> bytes:
    if f.get("ask"):
        return b""
    slots = f.get("slots", [])
    if len(slots) > SAT_SLOTS:
        _bad(Err.BAD_VALUE, f"SAT_LIST: {len(slots)} slots")
    out = bytes((len(slots),))
    for s in slots:
        name = s.get("name", "").encode("utf-8")
        if len(name) > SAT_NAME_MAX:
            _bad(Err.BAD_VALUE, f"name: {len(name)} bytes, at most {SAT_NAME_MAX}")
        out += struct.pack("<BIIB", s.get("present", 0), s.get("cat", 0), s.get("epoch_s", 0), len(name)) + name
    return out


def _sat_list_decode(p: bytes) -> dict:
    if not p:
        return {"ask": True}
    if p[0] > SAT_SLOTS:
        _bad(Err.BAD_VALUE, f"SAT_LIST: {p[0]} slots")
    at, slots = 1, []
    for _ in range(p[0]):
        if len(p) < at + 10:
            _bad(Err.BAD_LENGTH, f"SAT_LIST: slot {len(slots)}")
        present, cat, epoch, n = struct.unpack_from("<BIIB", p, at)
        if n > SAT_NAME_MAX or present > 1:
            _bad(Err.BAD_VALUE, f"SAT_LIST: slot {len(slots)}")
        if len(p) < at + 10 + n:
            _bad(Err.BAD_LENGTH, f"SAT_LIST: slot {len(slots)}")
        slots.append({"present": present, "cat": cat, "epoch_s": epoch,
                      "name": p[at + 10:at + 10 + n].decode("utf-8", "replace")})
        at += 10 + n
    if at != len(p):
        _bad(Err.BAD_LENGTH, f"SAT_LIST: {len(p) - at} bytes past the slots")
    return {"ask": False, "slots": slots}


def _sat_set_encode(f: dict) -> bytes:
    name, l1, l2 = (f.get(k, "").encode("ascii") for k in ("name", "line1", "line2"))
    if f.get("slot", 0) >= SAT_SLOTS or not 1 <= len(name) <= SAT_NAME_MAX or len(l1) != SAT_LINE or len(l2) != SAT_LINE:
        _bad(Err.BAD_VALUE, "SAT_SET: slot, name or lines")
    return bytes((f["slot"], len(name))) + name + l1 + l2


def _sat_set_decode(p: bytes) -> dict:
    if len(p) < 2 or len(p) != 2 + p[1] + 2 * SAT_LINE:
        _bad(Err.BAD_LENGTH, f"SAT_SET: {len(p)} bytes")
    if p[0] >= SAT_SLOTS or not 1 <= p[1] <= SAT_NAME_MAX:
        _bad(Err.BAD_VALUE, "SAT_SET: slot or name length")
    n = p[1]
    return {"slot": p[0], "name": p[2:2 + n].decode("utf-8", "replace"),
            "line1": p[2 + n:2 + n + SAT_LINE].decode("latin-1"), "line2": p[2 + n + SAT_LINE:].decode("latin-1")}


def _tuner_mem_check(s: dict, at: int) -> None:
    if s["flags"] & ~(TUNER_MEM_STORED | TUNER_MEM_CARRIED) or (s["flags"] & TUNER_MEM_STORED and s["band"] >= TUNER_BANDS):
        _bad(Err.BAD_VALUE, f"TUNER_MEM: slot {at}")


def _tuner_mem_encode(f: dict) -> bytes:
    if f.get("ask"):
        return b""
    slots = f.get("slots", [])
    if len(slots) > TUNER_MEM_SLOTS:
        _bad(Err.BAD_VALUE, f"TUNER_MEM: {len(slots)} slots")
    out = bytes((len(slots),))
    for i, s in enumerate(slots):
        _tuner_mem_check(s, i)
        out += struct.pack("<BBBBBIH", s["flags"], s["band"], s["side"], s["l_mask"], s["c_mask"], s["hz"], s["swr_x100"])
    return out


def _tuner_mem_decode(p: bytes) -> dict:
    """An ask is empty; the radio's list is u8 n then n rows of 11 bytes: flags, band, side, l_mask, c_mask, u32 Hz, u16 SWR x100."""
    if not p:
        return {"ask": True}
    if p[0] > TUNER_MEM_SLOTS:
        _bad(Err.BAD_VALUE, f"TUNER_MEM: {p[0]} slots")
    if len(p) != 1 + p[0] * TUNER_MEM_ROW:
        _bad(Err.BAD_LENGTH, f"TUNER_MEM: {len(p)} bytes for {p[0]} slots")
    slots = []
    for i in range(p[0]):
        s = dict(zip(("flags", "band", "side", "l_mask", "c_mask", "hz", "swr_x100"),
                     struct.unpack_from("<BBBBBIH", p, 1 + i * TUNER_MEM_ROW)))
        _tuner_mem_check(s, i)
        slots.append(s)
    return {"ask": False, "slots": slots}


def tuner_clear_why(detail: int) -> str:
    """The reason in ERROR 7's detail when TUNER_MEM_CLEAR was refused (0 or an unknown one: busy, no reason given)."""
    return TUNER_CLEAR_WHY.get(detail, "busy")


_JS8_CODEC[T.TUNER_MEM] = (_tuner_mem_encode, _tuner_mem_decode)
_JS8_CODEC[T.SAT_LIST] = (_sat_list_encode, _sat_list_decode)
_JS8_CODEC[T.SAT_SET] = (_sat_set_encode, _sat_set_decode)


def _key_list_encode(f: dict) -> bytes:
    if f.get("ask"):
        return b""
    slots = f.get("slots", [])
    if len(slots) != KEY_SLOTS:
        _bad(Err.BAD_VALUE, f"KEY_LIST: {len(slots)} slots, the radio lists all {KEY_SLOTS}")
    out = bytes((len(slots),))
    for s in slots:
        net = s.get("net", "").encode("utf-8")
        if len(net) > KEY_NET_MAX:
            _bad(Err.BAD_VALUE, f"net: {len(net)} bytes, at most {KEY_NET_MAX}")
        out += struct.pack("<BHB", s.get("present", 0), s.get("id", 0), len(net)) + net
    return out


def _key_list_decode(p: bytes) -> dict:
    if not p:
        return {"ask": True}
    if p[0] != KEY_SLOTS:
        _bad(Err.BAD_VALUE, f"KEY_LIST: {p[0]} slots, the radio lists all {KEY_SLOTS}")
    at, slots = 1, []
    for _ in range(p[0]):
        if len(p) < at + 4:
            _bad(Err.BAD_LENGTH, f"KEY_LIST: slot {len(slots)}")
        present, kid, n = struct.unpack_from("<BHB", p, at)
        if n > KEY_NET_MAX or present > 1:
            _bad(Err.BAD_VALUE, f"KEY_LIST: slot {len(slots)}")
        if len(p) < at + 4 + n:
            _bad(Err.BAD_LENGTH, f"KEY_LIST: slot {len(slots)}")
        slots.append({"present": present, "id": kid, "net": p[at + 4:at + 4 + n].decode("utf-8", "replace")})
        at += 4 + n
    if at != len(p):
        _bad(Err.BAD_LENGTH, f"KEY_LIST: {len(p) - at} bytes past the slots")
    return {"ask": False, "slots": slots}


def _key_set_encode(f: dict) -> bytes:
    net, master = f.get("net", "").encode("utf-8"), bytes(f.get("master", b""))
    if (f.get("slot", 0) >= KEY_SLOTS or len(net) > KEY_NET_MAX or len(master) != KEY_MASTER
            or any(c < 0x20 or c > 0x7E for c in net)):
        _bad(Err.BAD_VALUE, "KEY_SET: slot, net name or master")
    return bytes((f.get("slot", 0), len(net))) + net + master


def _key_set_decode(p: bytes) -> dict:
    if len(p) < 2 or len(p) != 2 + p[1] + KEY_MASTER:
        _bad(Err.BAD_LENGTH, f"KEY_SET: {len(p)} bytes")
    if p[0] >= KEY_SLOTS or p[1] > KEY_NET_MAX:
        _bad(Err.BAD_VALUE, "KEY_SET: slot or net name length")
    if any(c < 0x20 or c > 0x7E for c in p[2:2 + p[1]]):
        _bad(Err.BAD_VALUE, "KEY_SET: the net name is printable ASCII")
    n = p[1]
    return {"slot": p[0], "net": p[2:2 + n].decode("utf-8", "replace"), "master": p[2 + n:]}


def _wefax_line_check(f: dict, nbytes: int) -> None:
    """WEFAX_LINE: a part of 1 to 640 pixels, two to a byte, from an even x0 inside the line."""
    w, x0 = f.get("width", 0), f.get("x0", 0)
    if not 0 < w <= WEFAX_W or x0 & 1 or x0 >= w:
        _bad(Err.BAD_VALUE, f"WEFAX_LINE: width {w}, x0 {x0}")
    n = min(2 * nbytes, w - x0)
    if nbytes == 0 or (n + 1) // 2 != nbytes or n > WEFAX_PART:
        _bad(Err.BAD_LENGTH, f"WEFAX_LINE: {nbytes} bytes for {n} pixels")


def _wefax_line_encode(f: dict) -> bytes:
    px = bytes(f.get("pixels", b""))
    _wefax_line_check(f, len(px))
    return struct.pack("<BHHH", f.get("pic", 0), f.get("line", 0), f["width"], f.get("x0", 0)) + px


def _wefax_line_decode(p: bytes) -> dict:
    if len(p) < 7:
        _bad(Err.BAD_LENGTH, f"WEFAX_LINE: {len(p)} bytes")
    pic, line, width, x0 = struct.unpack_from("<BHHH", p, 0)
    f = {"pic": pic, "line": line, "width": width, "x0": x0, "pixels": p[7:]}
    _wefax_line_check(f, len(p) - 7)
    return f


_JS8_CODEC[T.KEY_LIST] = (_key_list_encode, _key_list_decode)
_JS8_CODEC[T.KEY_SET] = (_key_set_encode, _key_set_decode)
_JS8_CODEC[T.WEFAX_LINE] = (_wefax_line_encode, _wefax_line_decode)


# ---- the serial update (1.5, cap bit 28; docs/serial-update.md section 4) ----
# Offsets count from 0x08020000 (sector 1). Each payload has an exact length: short or long is ERROR 2.
UPD_BASE = 0x08020000
UPD_END = 0x160000                               # 1,441,792 bytes: the end of sector 11 (layout-11)
UPD_ALIGN, UPD_CHUNK_MIN, UPD_CHUNK_MAX = 32, 32, 992
UPD_READ_MAX = PAYLOAD_MAX - 4
UPD_BEGIN_LEN, UPD_STATE_LEN = 72, 46
UPD_STOCK_END = 0x160000                         # 1,441,792 bytes: the end of sector 11, stock mode's ceiling
UPD_FLAG_STOCK = 0x01                            # UPDATE_BEGIN's flags byte (sent only when set): the maker's firmware
UPD_FLAG_ERASE = 0x02                            # only with it: OpenPMR's channels, settings and keys erased too
UPD_STATES = ("idle", "confirm up", "refused", "erasing", "receiving", "checking", "vectors", "done", "failed", "waiting")
UPD_REASONS = ("none", "transmitting", "a TX request waits", "battery under the warning level",
               "battery under the floor", "model", "image checks", "flash error", "SHA-256",
               "settings not saved", "a stock file without the stock flag")
UPD_ACKS = ("OK", "bad CRC", "not the next offset", "flash error")
_UPD_TYPES = {T.UPDATE_BEGIN, T.UPDATE_STATE, T.UPDATE_CHUNK, T.UPDATE_ACK, T.UPDATE_END, T.FLASH_READ, T.FLASH_DATA,
              T.UPDATE_GET}
_UPD_BEGIN, _UPD_STATE = "<I32sBBH32s", "<BBII32sBBH"
_UPD_STATE_NAMES = ("state", "reason", "next", "size", "sha256", "erased", "to_erase", "held")


def _upd_chunk_ok(n: int) -> bool:
    return UPD_CHUNK_MIN <= n <= UPD_CHUNK_MAX and n % UPD_ALIGN == 0


def _upd_decode(mtype: T, p: bytes) -> dict:
    """The update messages' fields, with the radio's length and value checks (as firmware/oproto)."""
    def length(ok: bool) -> None:
        if not ok:
            raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: {len(p)} bytes")

    def value(ok: bool, what: str) -> None:
        if not ok:
            raise OprotoError(Err.BAD_VALUE, f"{mtype.name}: {what}")

    def span(off: int, n: int, end: int = UPD_END) -> None:
        value(off <= end and n <= end - off, f"{n} bytes at 0x{off:x} leave sectors 1-11")

    if mtype == T.UPDATE_BEGIN:
        flags = p[UPD_BEGIN_LEN] if len(p) == UPD_BEGIN_LEN + 1 else 0
        length(len(p) == UPD_BEGIN_LEN or (len(p) == UPD_BEGIN_LEN + 1 and flags != 0))   # no flag: 72 bytes
        value(flags in (0, UPD_FLAG_STOCK, UPD_FLAG_STOCK | UPD_FLAG_ERASE), f"flags {flags}")
        size, sha, model, variant, chunk, first = struct.unpack(_UPD_BEGIN, p[:UPD_BEGIN_LEN])
        value(1 <= size <= (UPD_STOCK_END if flags else UPD_END), f"size {size}")
        value(_upd_chunk_ok(chunk), f"chunk {chunk}")
        f = {"size": size, "sha256": sha, "model": model, "variant": variant, "chunk": chunk, "first": first}
        if flags:
            f["flags"] = flags
        return f
    if mtype == T.UPDATE_STATE:
        length(len(p) == UPD_STATE_LEN)
        f = dict(zip(_UPD_STATE_NAMES, struct.unpack(_UPD_STATE, p)))
        value(f["state"] < len(UPD_STATES) and f["reason"] < len(UPD_REASONS), f"state {f['state']}, reason {f['reason']}")
        return f
    if mtype == T.UPDATE_CHUNK:
        length(len(p) >= 8 and _upd_chunk_ok(len(p) - 8))
        offset, crc = struct.unpack_from("<II", p)
        value(offset % UPD_ALIGN == 0, f"offset 0x{offset:x}")
        span(offset, len(p) - 8, UPD_STOCK_END)
        return {"offset": offset, "crc": crc, "data": p[8:]}
    if mtype == T.UPDATE_ACK:
        length(len(p) == 5)
        nxt, status = struct.unpack("<IB", p)
        value(status < len(UPD_ACKS), f"status {status}")
        return {"next": nxt, "status": status}
    if mtype == T.UPDATE_END:
        length(not p)
        return {}
    if mtype == T.FLASH_READ:
        length(len(p) == 6)
        offset, n = struct.unpack("<IH", p)
        value(1 <= n <= UPD_READ_MAX, f"length {n}")
        span(offset, n)
        return {"offset": offset, "length": n}
    if mtype == T.FLASH_DATA:
        length(5 <= len(p) <= 4 + UPD_READ_MAX)
        offset = struct.unpack_from("<I", p)[0]
        span(offset, len(p) - 4)
        return {"offset": offset, "data": p[4:]}
    length(len(p) in (0, 4))                       # UPDATE_GET: the size optional
    if not p:
        return {}
    size = struct.unpack("<I", p)[0]
    value(1 <= size <= UPD_END, f"size {size}")
    return {"size": size}


def _upd_encode(mtype: T, f: dict) -> bytes:
    for k in ("sha256", "first"):
        if k in f and len(f[k]) != 32:
            raise OprotoError(Err.BAD_LENGTH, f"{mtype.name}: {k} of {len(f[k])} bytes")
    if mtype == T.UPDATE_BEGIN:
        p = struct.pack(_UPD_BEGIN, f["size"], bytes(f["sha256"]), f.get("model", 0xFF), f.get("variant", 0xFF),
                        f["chunk"], bytes(f["first"]))
        if f.get("flags"):
            p += bytes([f["flags"]])                  # the flags byte only when a flag is set
    elif mtype == T.UPDATE_STATE:
        p = struct.pack(_UPD_STATE, *(bytes(f.get(n, bytes(32))) if n == "sha256" else f.get(n, 0) for n in _UPD_STATE_NAMES))
    elif mtype == T.UPDATE_CHUNK:
        data = bytes(f["data"])
        p = struct.pack("<II", f["offset"], f["crc"] if "crc" in f else zlib.crc32(data)) + data
    elif mtype == T.UPDATE_ACK:
        p = struct.pack("<IB", f["next"], f.get("status", 0))
    elif mtype == T.UPDATE_END:
        p = b""
    elif mtype == T.FLASH_READ:
        p = struct.pack("<IH", f["offset"], f["length"])
    elif mtype == T.FLASH_DATA:
        p = struct.pack("<I", f["offset"]) + bytes(f["data"])
    else:
        p = struct.pack("<I", f["size"]) if "size" in f else b""
    _upd_decode(mtype, p)                           # the same checks the radio makes
    return p
