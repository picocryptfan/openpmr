# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026  PMR-171 open-firmware project
"""The serial update from the command line: back up its sectors, write an image through the radio's writer, read the
update state (docs/serial-update.md). It follows the app's rules in web/serial-update.js and web/fwimage.js: the same
image checks, the window of chunks, the resends at the ACK's next offset, the resume after a lost link and the check
after the restart. No clock or port of its own: both come in, so the tests drive it with a fake radio."""
from __future__ import annotations

import hashlib
import struct
import time

from .oproto import (T, Err, Decoder, OprotoError, encode, decode_payload, CAP_UPDATE, UPD_READ_MAX, UPD_CHUNK_MIN,
                     UPD_STATES, PAYLOAD_MAX, CAP_CHS2, CAP_UPD11, CAP2_STORE)

FLASH, SECTOR = 0x08000000, 0x20000
APP_BASE, APP_END = 0x08020000, 0x08140000          # sectors 1-9
APP_END_11 = 0x08180000                              # sectors 1-11: a radio that reports bit 31 (layout-11-2)
FLASH_WORD = 32
SP_LOW, SP_HIGH = 0x24000000, 0x24100000             # the bootloader's stack check, strictly inside
BOOT_MAX = 0x1E0000
UNKNOWN_MARK = b"PMR171 UNKNOWN BOARD TEST IMAGE"    # tools/make-update.py's: a test image, never sent
VUB_MARK = b"PMR171 VUHF BENCH TEST IMAGE"           # and its V/UHF bench image
ALL = 0x3FE                                          # UPDATE_STATE held: bit n is sector n
ALL_11 = 0xFFE                                       # the same over sectors 1-11
CHUNK, WINDOW, TRIES, UPDATER = 992, {"usb": 16, "bluetooth": 4}, 5, "updater"
IDLE, CONFIRM, REFUSED, ERASING, RECEIVING, CHECKING, VECTORS, DONE, FAILED, WAITING = range(10)
WRITER = {ERASING, RECEIVING, CHECKING, VECTORS, DONE, FAILED, WAITING}

BAD_IMAGE = 6   # UPDATE_STATE's reason: the image checks
NOT_SAVED = 9   # UPDATE_STATE's reason with the confirm's state: the save before the writer failed
REASON = {
    1: "it is transmitting. Stop transmitting, then try again",
    2: "a TX request is waiting. Let it go, then try again",
    3: "its battery is under the low-battery warning level. Charge it, then try again",
    4: "its battery is too low for an update. Charge it, then try again",
    5: "this firmware is for another model of radio",
    6: "the firmware file didn't pass the radio's checks. Use another file",
    7: "the radio's flash gave an error. Write again; if it happens again, use the USB stick",
    8: "the firmware didn't arrive whole. Write again, or write your backup",
    9: "its settings weren't saved; the update goes on, and changes since the last save are lost",
}
ERR_WORDS = {
    Err.UNKNOWN_TYPE: "its firmware doesn't know this message",
    Err.BAD_LENGTH: "a message had the wrong length",
    Err.BAD_VALUE: "a value was out of range",
    Err.LISTEN_ONLY: "another app has control of the radio. Give it up there, then try again",
    Err.HELLO_FIRST: "it lost the session",
    Err.VERSION: "it speaks another version of the protocol",
    Err.BUSY: "it is busy",
}
NO_BIT28 = ("This radio's firmware doesn't offer the serial update (capability bit 28 is unset). "
            "--force skips this check, for the device runs only.")


def reason_words(r: int) -> str:
    return REASON.get(r, f"for a reason this tool doesn't know ({r})")


def state_words(st: dict) -> str:
    if st["state"] == REFUSED:
        return "The radio said no: " + reason_words(st["reason"]) + "."
    if st["state"] == FAILED:
        return "The update stopped: " + reason_words(st["reason"]) + "."
    return "The radio is " + UPD_STATES[st["state"]] + "."


def part_only(b: bytes) -> str:
    """Why a copy of sectors 1-9 or 1-11 holds only the first part of a firmware past sector 9, as fwimage.js partOnly: its
    sector 9 is full to the end, and sector 10 isn't in it or is blank. "" for any other file."""
    nine, wide = APP_END - APP_BASE, len(b) == APP_END_11 - APP_BASE
    if (len(b) != nine and not wide) or not b[nine - FLASH_WORD:nine].strip(b"\xff"):
        return ""
    if not wide:
        return "the firmware goes on past sector 9, so this is only part of it"
    return "" if b[nine:].strip(b"\xff") else "the firmware goes on past sector 9, and the radio gave sectors 10-11 as blank"


def check_image(data: bytes, end: int = APP_END_11) -> tuple:
    """(ok, padded image, errors, info), as fwimage.js checkImage: padded to a flash word, a blank tail cut."""
    img = bytes(data)
    errs, info = [], {"size": len(img)}
    if len(img) < 8:
        return False, img, [f"image too short for a vector table ({len(img)} bytes)"], info
    sp, reset = struct.unpack_from("<II", img)
    info.update(sp=sp, reset=reset)
    padded = img + b"\xff" * ((-len(img)) % FLASH_WORD)
    used = len(padded.rstrip(b"\xff"))
    keep = min(len(padded), max(SECTOR, -(-used // SECTOR) * SECTOR))
    info["blank_tail"] = len(padded) - keep
    if UNKNOWN_MARK in img:
        errs.append("this is the unknown-board test image: receive only on every radio, never a release")
    if VUB_MARK in img:
        errs.append("this is the V/UHF bench image: it keys 2 m and 70 cm on one bench only, never a release")
    if not SP_LOW < sp < SP_HIGH:
        errs.append(f"stack pointer 0x{sp:08X} outside 0x{SP_LOW:08X}-0x{SP_HIGH:08X}")
    top = APP_BASE + min(len(img), keep)
    if not reset & 1:
        errs.append(f"reset vector 0x{reset:08X} is not a Thumb address")
    elif not APP_BASE <= (reset & ~1) < top:
        errs.append(f"reset vector 0x{reset:08X} outside the image (0x{APP_BASE:08X}-0x{top:08X})")
    if APP_BASE + len(padded) > end or len(padded) > BOOT_MAX:
        errs.append(f"image of {len(padded)} bytes ends at 0x{APP_BASE + len(padded):08X}, "
                    f"past sector {(end - FLASH) // SECTOR - 1} (0x{end:08X})")
    info["last_sector"] = (APP_BASE + max(keep, 1) - 1 - FLASH) // SECTOR
    return not errs, padded[:keep], errs, info


MODELS = ("Q900", "AILUNCE", "QR20", "TBR-119", "PMR-119", "SJR-188", "PMR-171", "MX-1000")


def model_check(img: bytes, model: int) -> tuple:
    """(no, ask) from the image's model mark, vector word 7 (firmware/fwwriter/fw_mark.h): no, why it can't be written;
    ask, what the person must say yes to first. Empty strings for neither."""
    word = struct.unpack_from("<I", img, 28)[0] if len(img) >= 32 else 0
    if word >> 8 != 0x4D504F:
        return "", ("This file doesn't say which model of radio it is for; our older releases and the stock firmware don't. "
                    "Firmware for another model may not start, and then it takes the USB stick to bring the radio back.")
    if 0 <= model < 8 and word >> model & 1:
        return "", ""
    names = " and the ".join(n for i, n in enumerate(MODELS) if word >> i & 1) or "no model"
    return f"This firmware is for the {names}, not for this radio ({MODELS[model] if 0 <= model < 8 else f'model {model}'}).", ""


GUARD_END, STORE_NEW, STORE_OLD = 0x081C0000, 0x08180000, 0x08140000


def store_start(img: bytes) -> int | None:
    """Where an image keeps its settings, as fwimage.js storeStart: pmr171_flash_layout, four words just after the vectors.
    STORE_NEW since the settings, keys and channels share sectors 12-13 (CHS2), below it before; None without the table."""
    end, at = struct.pack("<I", GUARD_END), -1
    while (at := img.find(end, at + 1)) >= 0:
        if at < 12 or at % 4:
            continue
        a, b, lo = struct.unpack_from("<3I", img, at - 12)
        if lo in (STORE_OLD, STORE_NEW) and lo <= a < b <= GUARD_END and not (a | b) % SECTOR:
            return a
    return None


def store_here(radio: dict) -> bool | str:
    """What store_ask is to ask about, as serial-update.js storeHere: True the new store is in use; "shut" it is there,
    closed or damaged, or the radio can't say (its updater runs); False the older layout."""
    if radio.get("caps", 0) & CAP_CHS2:
        return True
    return "shut" if radio.get("caps2", 0) & CAP2_STORE or radio.get("release") == UPDATER else False


def store_ask(img: bytes, chs2: bool | str) -> str:
    """What to ask before an image goes on a radio with the new store (chs2: store_here's answer), as fwimage.js
    storeAsk; "" for nothing."""
    at = store_start(img) if chs2 else None
    if at is None or at >= STORE_NEW:
        return ""
    if chs2 == "shut":
        return (
            "This firmware is older than the way OpenPMR now keeps its settings and channels, and this radio's store isn't open: "
            "it is closed or damaged, or the radio is in its updater. The older firmware may start with the settings and keys from "
            "the day the radio got the new store, so check TX lock after it. It may also erase the settings, keys and channels "
            "saved since that day. To be safe, stop here, switch the radio off and on, and connect again: once its store is open, "
            "an older version erases nothing.")
    return ("This firmware is older than the way this radio now keeps its settings and channels. It starts with the settings "
            "and keys from the day the radio got the new store, or with default settings and no keys if a bigger firmware has been "
            "on the radio since, so check TX lock after it. It shows the channels from "
            "that day, or none, and can't save any. Nothing is erased: today's settings, keys and channels stay on the radio, "
            "and the next update to a newer version brings them back. What you change on the older version is dropped then.")


def held_sectors(held: int) -> list:
    return [n for n in range(1, 12) if held & (1 << n)]


def past_9(size: int) -> bool:
    """The image reaches sector 10, where releases to 1.0-beta1-test.13 kept the settings and keys."""
    return APP_BASE + size > APP_END


def radio_refusal(img: bytes, radio: dict) -> str:
    """Why this checked image can't go on this radio, or "" (layout-11): past sector 9 only with bit 31 (its writer takes
    sectors 1-11) and bit 30 (its settings have moved out of 10-11). The updater has no bit 30: it looks for itself."""
    caps = radio.get("caps", 0)
    if not past_9(len(img)):
        return ""
    if not caps & CAP_UPD11:
        return ("This firmware is too big for the one on the radio to write. "
                "Put a release on the radio first that can write bigger ones (the release notes name it), start it once, then write this one")
    if radio.get("release") != UPDATER and not caps & CAP_CHS2:
        return ("This firmware goes where the radio may still keep its settings and keys: its new settings store isn't in use. "
                "Switch the radio off and on, then connect again. "
                "If its screen still says the store is closed, damaged or not moved, use Reset store in its settings first")
    return ""


KEPT = ("The radio said no: the radio still keeps settings and keys from 1.0-beta1-test.13 or older where this firmware goes. "
        "Put a smaller release on it first (the release notes name it), start it once, then write this one.")


ASK_ON_RADIO = ("On the radio: press ▶ (RIGHT) to let this computer control it, or ◀ (LEFT) to say no. "
                "Waiting up to 60 s.")
NO_ANSWER = "Nobody answered on the radio, so nothing changed. Run the same command again, then press ▶ on the radio."


def access_words(reason: int) -> str:
    """Why the radio left this computer listen-only (protocol §5, ACCESS reasons)."""
    return {2: "The radio said no (◀ pressed, or no answer within 60 s). Wait 10 s, run the same command again, "
               "then press ▶ on the radio.",
            3: "Another app has control of the radio. Close it, or press ◀ on the radio to take control back, "
               "then run the same command again."}.get(
        reason, f"The radio didn't give this computer control (reason {reason}). Run the same command again.")


class UpdateError(Exception):
    """A stop in plain words; kind: refused, stopped, waiting (run again to carry on) or check."""

    def __init__(self, words: str, kind: str):
        super().__init__(words)
        self.kind = kind


class LinkLost(OSError):
    pass


class RadioError(Exception):
    def __init__(self, code: int, about: int, detail: int = 0):
        self.code, self.about, self.detail = code, about, detail
        super().__init__(ERR_WORDS.get(code, f"error {code}"))


class Clock:
    now = staticmethod(time.monotonic)
    sleep = staticmethod(time.sleep)


def parse_hello_ack(p: bytes) -> dict:
    names = ("major", "minor", "max_payload", "model", "variant", "caps", "access")
    f = dict(zip(names, struct.unpack_from("<BBHBBIB", p)))
    if len(p) > 11:                                          # 1.3: the release name, n8 then its bytes
        f["release"] = bytes(p[12:12 + p[11]]).decode("utf-8", "replace")
        if len(p) >= 16 + p[11]:                             # the second capability word, absent from older radios
            f["caps2"] = struct.unpack_from("<I", p, 12 + p[11])[0]
    return f


class Link:
    """One open port: frames out, frames in, PING answered, the last UPDATE_STATE kept."""

    def __init__(self, t, clock):
        self.t, self.clock, self.dec = t, clock, Decoder()
        self.seq, self.queue, self.radio, self.after_end = 0, [], {}, False

    @property
    def release(self) -> str:
        return self.radio.get("release", "")

    def send(self, mtype, fields=None) -> int:
        self.seq = (self.seq + 1) & 0xFF
        try:
            self.t.write(encode(mtype, self.seq, fields or {}))
        except OSError as e:
            raise LinkLost(str(e)) from e
        return self.seq

    def _pump(self, timeout: float) -> None:
        try:
            data = self.t.read(timeout)
        except OSError as e:
            raise LinkLost(str(e)) from e
        for mtype, seq, p in self.dec.feed(data, int(self.clock.now() * 1000)):
            try:
                f = parse_hello_ack(p) if mtype == T.HELLO_ACK else decode_payload(mtype, p)
            except (OprotoError, struct.error):
                continue                                     # a frame this tool can't read: skipped
            if mtype == T.PING:
                self.send(T.PONG, {"token": f["token"]})
                continue
            self.queue.append((mtype, seq, f))
        del self.queue[:-64]

    def wait_for(self, types, timeout: float, seq=None, about=()):
        """The first frame of `types`, or None after `timeout`; RadioError on an ERROR about `seq` or a type in `about`."""
        end = self.clock.now() + timeout
        while True:
            for i, (m, s, f) in enumerate(self.queue):
                if m in types:
                    del self.queue[i]
                    return f
                if m == T.ERROR and (f["about_seq"] == seq and seq is not None or f["about_type"] in about):
                    del self.queue[i]
                    raise RadioError(f["code"], f["about_type"], f["detail"])
            left = end - self.clock.now()
            if left <= 0:
                return None
            self._pump(min(left, 0.25))

    def request(self, mtype, fields, reply, timeout: float = 2.0) -> dict:
        self.queue = [q for q in self.queue if q[0] not in reply]
        f = self.wait_for(reply, timeout, self.send(mtype, fields))
        if f is None:
            raise LinkLost(f"no answer to {T(mtype).name}")
        return f

    def hello(self, control: bool = True, say=None, accept_s: float = 62.0) -> dict:
        """HELLO, then control unless `control` is False (the check after the end needs none)."""
        self.radio = self.request(T.HELLO, {"major": 1, "minor": 5, "max_payload": PAYLOAD_MAX,
                                            "name": "pmr171 command line"}, {T.HELLO_ACK})
        if control and self.release != UPDATER:              # the writer takes the update from any HELLO
            self.send(T.CONTROL, {"want": 1})
            a = self.wait_for({T.ACCESS}, 1.0)
            if a and a["access"] == 1:                       # the radio asks the person at it (protocol §2)
                if say:
                    say(ASK_ON_RADIO)
                end = self.clock.now() + accept_s
                while a["access"] == 1 and self.clock.now() < end:  # a PING every 1.5 s: 5 s silent closes the session
                    a = self.wait_for({T.ACCESS}, min(1.5, max(0.0, end - self.clock.now()))) or a
                    if a["access"] == 1:
                        self.send(T.PING, {"token": self.seq})
                if a["access"] == 1:
                    raise UpdateError(NO_ANSWER, "refused")
            if a and a["access"] != 2:
                raise UpdateError(access_words(a["reason"]), "refused")
        return self.radio

    def close(self) -> None:
        try:
            self.t.close()
        except OSError:
            pass


class Updater:
    """opener() opens the port (again after the writer's re-enumeration) or raises OSError while it's away."""

    def __init__(self, opener, say=print, clock=None, bluetooth=False, force=False,
                 link_s=30.0, confirm_s=45.0, done_s=120.0, ack_s=2.0):
        self.opener, self.say, self.clock = opener, say, clock or Clock()
        self.bluetooth, self.force = bluetooth, force
        self.link_s, self.confirm_s, self.done_s, self.ack_s = link_s, confirm_s, done_s, ack_s
        self.link, self.job, self.ended = None, None, False

    # ---- the link ----
    def connect(self, cap: float | None = None, control: bool = True) -> Link:
        end = self.clock.now() + (cap or self.link_s)
        while True:
            try:
                link = Link(self.opener(), self.clock)
                try:
                    link.hello(control=control and not self.ended, say=self.say)
                except LinkLost:
                    link.close()
                    raise
                link.after_end = self.ended
                self.link = link
                return link
            except OSError:
                if self.clock.now() >= end:
                    raise UpdateError(f"The radio didn't come back within {round(cap or self.link_s)} s. Plug it in and "
                                      "turn it on, then run the same command again to carry on.", "waiting") from None
                self.clock.sleep(0.5)

    def drop(self) -> None:
        if self.link:
            self.link.close()
        self.link = None

    def check_cap(self, link: Link) -> bool:
        has = bool(link.radio.get("caps", 0) & CAP_UPDATE)
        if not has and not self.force:
            raise UpdateError(NO_BIT28, "refused")
        return has

    def state(self, link: Link, size: int | None = None) -> dict:
        return link.request(T.UPDATE_GET, {} if size is None else {"size": size}, {T.UPDATE_STATE})

    def status(self, size: int | None = None) -> tuple:
        link = self.link or self.connect(control=False)      # UPDATE_GET reads only: nothing to accept on the radio
        self.check_cap(link)
        return link.radio, self.state(link, size)

    # ---- back up: sectors 1-9 (1-11 with bit 31) over FLASH_READ, the blank ones skipped and left 0xFF ----
    def backup(self) -> tuple:
        link = self.link or self.connect()
        wide = bool(link.radio.get("caps", 0) & CAP_UPD11)   # layout-11-2: sectors 1-11 from a radio with bit 31
        mask = ALL_11 if wide else ALL
        held = (self.state(link)["held"] & mask if self.check_cap(link) else mask) or mask   # none held from an app: all
        if link.release == UPDATER:
            raise UpdateError("The radio's writer is running, so its flash is part-written: no backup now.", "refused")
        most = min(UPD_READ_MAX, link.radio.get("max_payload", PAYLOAD_MAX) - 4)
        buf = bytearray(b"\xff" * ((APP_END_11 if wide else APP_END) - APP_BASE))
        for n in held_sectors(held):
            for off in range((n - 1) * SECTOR, n * SECTOR, most):
                ln = min(most, n * SECTOR - off)
                buf[off:off + ln] = self.read(link, off, ln)
        secs, nine = held_sectors(held), APP_END - APP_BASE
        if not buf[nine:].strip(b"\xff"):                    # nothing in 10-11: the size every release reads
            buf, secs = buf[:nine], [n for n in secs if n <= 9]
        return bytes(buf), secs

    def read(self, link: Link, offset: int, length: int) -> bytes:
        for t in range(1, 4):
            try:
                f = link.request(T.FLASH_READ, {"offset": offset, "length": length}, {T.FLASH_DATA})
                if f["offset"] == offset and len(f["data"]) == length:
                    return f["data"]
                if t == 3:
                    raise UpdateError("The radio sent other bytes than the ones asked for.", "stopped")
            except RadioError as e:                           # a refusal isn't asked again
                raise UpdateError(f"The radio refused the read at 0x{offset:x}: {e}.", "refused") from None
            except LinkLost:
                if t == 3:
                    raise
        raise AssertionError("unreachable")

    # ---- write: UPDATE_BEGIN, ▶ on the radio, the chunks, UPDATE_END, the restart and its check ----
    def chunk(self, link: Link) -> int:
        return max(UPD_CHUNK_MIN, min(CHUNK, (link.radio.get("max_payload", PAYLOAD_MAX) - 8) & ~31))

    def prepare(self, image: bytes, release: str | None = None) -> dict:
        ok, img, errs, _ = check_image(image)
        part = part_only(bytes(image)) if ok else ""         # a copy may hold only part of a firmware
        if part:
            ok, errs = False, [part]
        if not ok:
            raise UpdateError("This firmware can't be written: " + "; ".join(errs) + ".", "refused")
        self.job = {"image": img, "sha": hashlib.sha256(img).digest(), "size": len(img), "release": release}
        return self.job

    def check_model(self, link: Link) -> str:
        """Refuses another model's image; else what to ask first, "" for nothing."""
        no, ask = model_check(self.job["image"], link.radio.get("model", 0xFF))
        if no:
            raise UpdateError(no + " Nothing was written.", "refused")
        return ask

    def check_older(self, link: Link) -> str:
        """What to ask before an image from before the new store goes on a radio that has it, "" for nothing."""
        return store_ask(self.job["image"], store_here(link.radio))

    def resumable(self, link: Link) -> bool:
        """The radio's writer holds this image: carry on at its next offset, no UPDATE_BEGIN, no backup."""
        st = self.state(link)
        return st["state"] in WRITER and st["size"] == self.job["size"] and st["sha256"] == self.job["sha"]

    def write(self, resume: bool = False) -> dict:
        self.ended, self.need_begin, self.shown, self.odd_end = False, not resume, None, 0.0
        self.done_end = self.end_at = 0.0
        while True:
            try:
                link = self.link or self.connect(max(1.0, self.done_end - self.clock.now()) if self.ended else None)
                if self.ended and link.after_end and link.release != UPDATER:
                    return self.verify(link)
                if self.ended and self.clock.now() > self.done_end:
                    raise UpdateError("The radio hasn't come back after the update. Turn it off and on, then run "
                                      "`pmr171 fw status`.", "check")
                if self.need_begin:
                    self.begin(link)
                    continue
                if self.step(link, self.state(link)):
                    continue
                self.clock.sleep(0.5)
            except LinkLost:
                self.drop()
                if not self.ended:
                    self.show("the link went: waiting for the radio to come back")

    def show(self, words: str) -> None:
        if words != self.shown:
            self.shown = words
            self.say(words)

    def begin(self, link: Link) -> None:
        self.check_model(link)
        j = self.job
        why = radio_refusal(j["image"], link.radio)
        if why:
            raise UpdateError(why + ". Nothing was written.", "refused")
        try:
            st = link.request(T.UPDATE_BEGIN, {"size": j["size"], "sha256": j["sha"], "model": 0xFF, "variant": 0xFF,
                                               "chunk": self.chunk(link), "first": j["image"][:32]}, {T.UPDATE_STATE})
        except RadioError as e:
            raise UpdateError(f"The radio didn't take the update: {e}.", "refused") from None
        self.need_begin = False
        self.confirm_end = self.clock.now() + self.confirm_s
        if st["state"] == REFUSED and st["reason"] == BAD_IMAGE and past_9(j["size"]):
            raise UpdateError(KEPT, "refused")        # check_image passed, so it is the radio's look at sectors 10-11
        if st["state"] in (REFUSED, IDLE):
            raise UpdateError(state_words(st), "refused")

    def step(self, link: Link, st: dict) -> bool:
        """One look at the radio's state; True to look again at once."""
        s, j = st["state"], self.job
        if s in WRITER and link.release != UPDATER and not self.ended:
            self.odd_end = self.odd_end or self.clock.now() + self.link_s
            if self.clock.now() > self.odd_end:
                raise UpdateError(f"The radio's writer runs, but it names itself {link.release!r}, not {UPDATER!r}: "
                                  "run `pmr171 fw status`, then the same command again.", "stopped")
            link.hello(control=False)                        # the writer took a link that stayed up
            return False
        self.odd_end = 0.0
        if s == CONFIRM:
            left = self.confirm_end - self.clock.now()
            if left <= 0:
                raise UpdateError("The radio didn't go ahead with the update, so nothing changed. Run the same "
                                  "command again.", "refused")
            if st["reason"] == NOT_SAVED:
                self.show("The radio says " + reason_words(NOT_SAVED) + ".")
            else:
                self.show("the radio shows the update notice: it goes ahead in 5 s (a key on the radio stops it)")
        elif s in (IDLE, REFUSED):
            if not self.ended:                               # after the end: the new firmware, before its HELLO
                raise UpdateError(state_words(st), "refused")
        elif s == ERASING:
            self.show(f"erasing: {st['erased']} of {st['to_erase']} sectors")
        elif s in (RECEIVING, WAITING):
            if st["size"] != j["size"] or st["sha256"] != j["sha"]:
                self.need_begin = True
                return True
            if self.ended and st["next"] < j["size"]:
                self.ended = False                           # the writer asks for the image again
            if not self.ended:
                self.send(link, st["next"])
                link.send(T.UPDATE_END)
                self.ended, self.done_end = True, self.clock.now() + self.done_s
                self.end_at = self.clock.now()
                self.show("checking the image on the radio")
                return True
            if st["next"] >= j["size"] and self.clock.now() - self.end_at > 3:
                link.send(T.UPDATE_END)                      # UPDATE_END lost on the way: again
                self.end_at = self.clock.now()
        elif s in (CHECKING, VECTORS):
            self.show("checking the image on the radio")
        elif s == DONE:
            self.show("written: the radio restarts")
            if not self.ended:
                self.ended, self.done_end = True, self.clock.now() + self.done_s
            self.clock.sleep(1.5)
            link.hello(control=False)                        # a link that stayed up; a USB port has gone by now
            link.after_end = True
            return True
        elif s == FAILED:
            raise UpdateError(state_words(st), "stopped")
        return False

    def send(self, link: Link, frm: int) -> None:
        """The chunks from the radio's next offset with a window unanswered; a refused one is sent again from the
        offset the ACK names; TRIES at one offset and it stops. LinkLost when the link goes."""
        img, size = self.job["image"], self.job["size"]
        win, tries, step = WINDOW["bluetooth" if self.bluetooth else "usb"], {}, max(1, size // 10)
        nxt = sent = frm
        inflight = []                                        # [offset, stale]

        def again(at: int) -> None:
            nonlocal nxt, sent
            tries[at] = tries.get(at, 0) + 1
            if tries[at] >= TRIES:
                raise UpdateError(f"The radio couldn't take the firmware at {100 * at // size}% after {tries[at]} tries: "
                                  "the link is too noisy. " + ("Connect the USB cable" if self.bluetooth else
                                  "Try another USB cable or port") + ", then run the same command again to carry on.",
                                  "waiting")
            for e in inflight:
                e[1] = True
            nxt = sent = at

        shown = -1
        while nxt < size:
            while sent < size and len(inflight) < win:
                ln = min(self.chunk(link), size - sent)
                link.send(T.UPDATE_CHUNK, {"offset": sent, "data": img[sent:sent + ln]})
                inflight.append([sent, False])
                sent += ln
            try:
                a = link.wait_for({T.UPDATE_ACK}, self.ack_s, about={T.UPDATE_CHUNK})
            except RadioError as e:
                raise UpdateError(f"The radio refused a chunk: {e}.", "stopped") from None
            if a is None:                                    # nothing back: the answers were lost
                inflight.clear()
                again(nxt)
                continue
            e = inflight.pop(0) if inflight else [0, True]
            if a["status"] == 0:
                if a["next"] > nxt:
                    nxt = a["next"]
                    sent = max(sent, nxt)
                if nxt // step != shown:
                    shown = nxt // step
                    self.say(f"writing: {100 * nxt // size}%")
            elif not e[1]:
                again(a["next"])

    def verify(self, link: Link) -> dict:
        """The new firmware: its release name, and the hash of what it runs against the file's."""
        j = self.job
        try:
            st = self.state(link, j["size"])
            if st["sha256"] != j["sha"]:
                raise UpdateError("The radio restarted, but its flash doesn't match the firmware that was sent. "
                                  "Write again, or write your backup.", "check")
            checked = "read back from the radio"
        except RadioError as e:
            if e.code != Err.UNKNOWN_TYPE:
                raise UpdateError(f"The radio restarted, but its flash couldn't be checked ({e}). Run `pmr171 fw "
                                  "status --hash N` to check it.", "check") from None
            checked = "checked by the radio's writer"         # a firmware without UPDATE_GET
        self.ended = False
        return {"release": link.release, "checked": checked, "sha256": j["sha"].hex(),
                "matches": not j["release"] or link.release == j["release"]}


class UsbReopener:
    """Opens a serial port, and again after the radio re-enumerates: the same USB ids and serial number."""

    def __init__(self, port: str, baud: int = 115200, dtr_rts=None):
        from serial.tools import list_ports
        self.list_ports, self.port, self.baud, self.dtr_rts = list_ports, port, baud, dtr_rts
        info = next((p for p in list_ports.comports() if p.device == port), None)
        self.key = (info.vid, info.pid, info.serial_number) if info and info.vid is not None else None

    def __call__(self):
        from .transport import SerialTransport
        dev = self.port
        if self.key:
            dev = next((p.device for p in self.list_ports.comports()
                        if (p.vid, p.pid, p.serial_number) == self.key), None)
            if dev is None:
                raise OSError("the radio's USB port isn't back yet")
        return SerialTransport(dev, self.baud, dtr_rts=self.dtr_rts)
