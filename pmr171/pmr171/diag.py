# SPDX-License-Identifier: GPL-3.0-or-later
"""The radio's insides over the open protocol (DIAG_GET, 0xD0) and a restart (RESTART, 0xD2): docs/protocol.md.
Reads need no control; the restart needs it, and a link of its own near the radio: the USB cable or Bluetooth."""
from __future__ import annotations

import struct

from .fwupdate import LinkLost, RadioError, UpdateError, UPDATER
from .oproto import CAP2_DIAG, DIAG_SECTOR, RESTART_NOT_SAVED, RESTART_SAVE, RESTART_UNSAVED, Err, T

# Each section's words in order; a newer radio adds words at the end, kept under "more".
SECTIONS = {
    0: ("reset_cause", "uptime_ms", "faulted_starts", "fault_mark", "fault_pc", "fault_lr", "fault_cfsr", "fault_hfsr",
        "fault_bfar", "fault_ipsr",
        "diag_magic", "rcc_rsr", "dim_ticks", "backlight", "display", "power_key", "polls", "leds", "expanders",
        "panel_reset", "lcd_cmd", "lcd_bytes", "lcd_errors", "spi2", "exp0_in", "spi2_cfg2", "rx_set", "rx_store",
        "lcd_dma", "lcd_dma_fb", "wf_lines", "bk_seq", "scope_bad", "last_end"),
    1: ("magic", "keyups", "tx_hz", "keyed_ms", "fwd_mw", "rev_mw", "swr_x100", "step", "dac", "factor_x1000", "scales",
        "flags", "temp_kp", "temp_un", "counts", "rest", "first", "steady", "info", "now", "supply", "supply_lo"),
    2: ("init", "last_save", "error", "error_bits", "pages", "slots", "ecc", "autosaves", "autosaves_failed",
        "autosaves_skipped"),
}
FAULT_MARK = 0xFA17FA17
FAULTS = {2: "NMI", 3: "HardFault", 4: "MemManage", 5: "BusFault", 6: "UsageFault", 15: "a stall while keyed"}
# last_end: how the start before this one ended; 0 is anything else (the power, a restart somebody asked for)
ENDS = {1: "a crash", 2: "a hang the watchdog ended", 3: "a crash, and the radio was in its rescue"}
PAGES = ("erased", "neither erased nor marked", "receiving", "received", "valid")
# The app's own file (web/devreport.js) leaves these out, and so does `pmr171 diag` without --full: what comes from the
# unit's calibration (the drive outputs, the power factor, the meter's trims and raw readings) and the exact frequency.
PRIVATE = ("tx_hz", "dac", "factor_x1000", "scales", "counts", "rest", "first", "steady", "now")
HASH_TRIES = 3            # a sector written during its hash (ERROR 7, detail 1): asked again
OLD = "This radio's firmware doesn't have the reports yet: update it first."
WORDS = {Err.BUSY: "the radio is transmitting, a key-up waits, or it is busy with another request",
         Err.LINK_REFUSED: "only from a program with its own link to the radio, by USB cable or Bluetooth", Err.LISTEN_ONLY: "the radio didn't give this link control"}


def name_words(section: int, data: bytes) -> dict:
    w = struct.unpack(f"<{len(data) // 4}I", data)
    names = SECTIONS[section]
    out = dict(zip(names, w))
    if len(w) > len(names):
        out["more"] = list(w[len(names):])
    if section == 2 and "slots" in out:
        out["slots_used"], out["slots_total"] = out["slots"] & 0xFFFF, out["slots"] >> 16
    return out


def _link(u, control: bool = False):
    link = u.link or u.connect(control=control)
    if not link.radio.get("caps2", 0) & CAP2_DIAG:
        raise UpdateError(OLD, "refused")
    return link


def _refused(e) -> UpdateError:
    return UpdateError(f"The radio refused: {WORDS.get(e.code, e)}.", "refused")


def _ask(link, mtype, fields, reply, timeout):
    try:
        return link.request(mtype, fields, {reply}, timeout)
    except RadioError as e:
        raise _refused(e) from None
    except LinkLost as e:
        raise UpdateError(f"The link was lost: {e}.", "stopped") from None


def read(u, sections=(0, 1, 2)) -> dict:
    """The sections by number, each its words by name."""
    link = _link(u)
    return {s: name_words(s, _ask(link, T.DIAG_GET, {"section": s}, T.DIAG, 2.0)["data"]) for s in sections}


def sector_hash(u, sector: int) -> str:
    """One flash sector's SHA-256 in hex, worked out on the radio; its bytes never leave it."""
    link, f = _link(u), None
    for _ in range(HASH_TRIES):
        try:
            f = link.request(T.DIAG_GET, {"section": DIAG_SECTOR, "arg": sector}, {T.DIAG}, 5.0)
            break
        except RadioError as e:
            if (e.code, e.detail) != (Err.BUSY, 1):
                raise _refused(e) from None
        except LinkLost as e:
            raise UpdateError(f"The link was lost: {e}.", "stopped") from None
    if f is None:
        raise UpdateError("The radio kept saving to that sector while it worked the hash out: try again.", "stopped")
    if (f["section"], f["arg"]) != (DIAG_SECTOR, sector):
        raise UpdateError("The radio answered for another sector.", "stopped")
    return f["data"].hex()


def crashed(u) -> str:
    """How the radio's last start crashed, in words; empty when it didn't, or the radio can't say."""
    link = u.link or u.connect()
    if link.release == UPDATER or not link.radio.get("caps2", 0) & CAP2_DIAG:
        return ""
    try:
        return ENDS.get(name_words(0, link.request(T.DIAG_GET, {"section": 0}, {T.DIAG}, 2.0)["data"]).get("last_end"), "")
    except RadioError:
        return ""
    except LinkLost:
        u.drop()
        return ""


def _leave_rescue(u, link, back_s: float) -> int:
    """RESTART to the radio's rescue (docs/serial-update.md, boot-rescue): one normal start, its uptime (ms)."""
    _ask(link, T.RESTART, {"how": RESTART_UNSAVED}, T.RESTART, 5.0)
    u.say("The radio leaves its rescue and starts normally.")
    u.drop()
    end = u.clock.now() + back_s
    while u.clock.now() < end:
        u.clock.sleep(1.0)
        try:
            link = u.connect(max(1.0, end - u.clock.now()), control=False)
            if link.release != UPDATER:
                return _uptime(link) if link.radio.get("caps2", 0) & CAP2_DIAG else 0
        except OSError:
            pass
        u.drop()
    raise UpdateError(f"The radio didn't start normally within {back_s:.0f} s: write a working firmware with "
                      "pmr171 fw update.", "stopped")


def restart(u, save: bool = True, back_s: float | None = None) -> int:
    """RESTART, then the radio seen again with a new uptime (ms), which is returned. Over Bluetooth the answer can go
    with the link: then the new uptime alone says it restarted."""
    back_s = back_s or (90.0 if u.bluetooth else 40.0)        # finding a Bluetooth name takes 20 s a try
    link = u.link or u.connect(control=True)
    if link.release == UPDATER:
        return _leave_rescue(u, link, back_s)
    link = _link(u, control=True)
    before, t0 = _uptime(link), u.clock.now()
    try:
        how = link.request(T.RESTART, {"how": RESTART_SAVE if save else RESTART_UNSAVED}, {T.RESTART}, 20.0)["how"]
    except RadioError as e:
        raise _refused(e) from None
    except LinkLost:
        how = None
    if how == RESTART_NOT_SAVED:
        raise UpdateError("The settings were not saved, so the radio did not restart. pmr171 restart --no-save restarts it "
                          "without them: what changed since the last save is lost.", "stopped")
    try:                                          # the reset comes 200 ms after the answer; a key-up before it drops it
        if how is not None:
            link.wait_for((), 0.6, about={T.RESTART})
    except RadioError:
        raise UpdateError("A key-up came first, so the radio did not restart.", "stopped") from None
    except LinkLost:
        pass                                      # the port went away: the restart
    if how is None:
        u.say("No answer before the link dropped: looking whether the radio restarted.")
    else:
        u.say(("Settings saved; the radio restarts." if how == RESTART_SAVE else "The radio restarts, settings not saved.")
              + (" The Bluetooth link drops with it; connecting again." if u.bluetooth else ""))
    u.drop()
    end = u.clock.now() + back_s
    while u.clock.now() < end:
        u.clock.sleep(1.0)
        try:
            link = u.connect(max(1.0, end - u.clock.now()), control=False)
            since = (u.clock.now() - t0) * 1000
            up = _uptime(link)
            if up < since + before / 2:           # a new start, not older than t0; without one it is before + since or more
                if how is None and save:
                    u.say("The radio restarted. Whether it saved the settings first is not known: its answer never came.")
                return up
        except OSError:
            pass
        u.drop()
    raise UpdateError(f"The radio didn't restart, or didn't come back, within {back_s:.0f} s.", "stopped")


def _uptime(link) -> int:
    return name_words(0, _ask(link, T.DIAG_GET, {"section": 0}, T.DIAG, 2.0)["data"])["uptime_ms"]


def shared(d: dict) -> dict:
    """The sections with only what the app's report holds: no PRIVATE word, none this tool has no name for, whole MHz."""
    out = {n: {k: v for k, v in s.items() if k not in PRIVATE and k != "more"} for n, s in d.items()}
    if "tx_hz" in d.get(1, {}):
        out[1]["tx_mhz"] = d[1]["tx_hz"] // 1000000
    return out


def lines(d: dict, full: bool = False) -> list:
    """The sections as text: what the words say, then every word; only what the app's report holds, unless `full`."""
    d = d if full else shared(d)
    out = []
    s = d.get(0)
    if s:
        out.append(f"uptime   : {s['uptime_ms'] / 1000:.1f} s, reset cause 0x{s['reset_cause']:08x} (RCC_RSR), "
                   f"{s['faulted_starts']} faulted starts in a row before this one")
        if s["fault_mark"] == FAULT_MARK:
            what = FAULTS.get(s["fault_ipsr"], f"exception {s['fault_ipsr']}")
            out.append(f"fault    : {what} at PC 0x{s['fault_pc']:08x}, LR 0x{s['fault_lr']:08x}, CFSR 0x{s['fault_cfsr']:08x}")
        else:
            out.append("fault    : none since power-on")
    k = d.get(1)
    if k:
        mhz = f"{k['tx_hz'] / 1e6:.6f}" if full else k["tx_mhz"]
        out.append(f"key-up   : {k['keyups']} since the start; the last {mhz} MHz, {k['keyed_ms']} ms, step {k['step']}, "
                   f"{k['fwd_mw']} mW forward, SWR {k['swr_x100'] / 100:.2f}, trip reason {k['flags'] >> 8 & 0xFF}")
    st = d.get(2)
    if st and "slots" in st:
        state = [PAGES[x] if x < len(PAGES) else str(x) for x in (st["pages"] & 0xFF, st["pages"] >> 8 & 0xFF)]
        out.append(f"store    : page 10: {state[0]}, page 11: {state[1]}; {st['slots_used']} of {st['slots_total']} slots used, "
                   f"{st['last_save'] >> 16} saves, first error 0x{st['error']:08x}")
    for n, sec in d.items():
        out.append(f"section {n}: " + " ".join(f"{name}=0x{v:x}" if isinstance(v, int) else f"{name}={v}" for name, v in sec.items()))
    if full:
        out.append("With this unit's calibration words and the exact transmit frequency: leave --full off for a public report.")
    return out
