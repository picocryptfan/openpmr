"""The SWR rule for every script of ours that keys the radio: the one place its numbers are kept.

The maintainer's rule (25 Dec 2026): the SWR on transmit is always below 2; above that only a tuning carrier or a short test
key-up, 3 s at most each, and a tuning carrier only on the maintainer's word. The order is a test key-up, a reading under GO,
then the row.

GO is 1.5, not 2, because the radio may show less than the truth, the more so if its reflected detector is the weaker one. By how
much isn't known until a known mismatch has been measured.
Under about 0.7 W the radio works out no SWR and shows 1.00 for any load, and near 1 W a good load can show 2.0, so a reading
counts from MIN_W up."""
import calendar
import math
import os
import re
import time

GO = 1.5                 # a go is a reading under this
MIN_W = 2.0              # forward watts as the radio shows them, from which a reading counts
MOST = 2.0               # the rule's own limit: what ends a key-up under MIN_W, where a good load can show nearly this
RISE_S, RISE_MOST = 0.5, 3.0     # the first half second: the meter still rises, and only this ends a key-up
SPAN_S = 0.4             # a reading is this long of steady ones at least, not one pass
SHORT_S = 3.0            # a test key-up's and a tuning carrier's longest time on the air
GOOD_S = 120.0           # a reading stands this long: three or four key-ups 30 s apart. Wind, rain or a tuner's relay can
                         # change the match, and a new test key-up costs 2 s
SHORT_MOST_W = 8.0       # a test key-up or a tuning carrier that shows this much ends: a wrong --test-step is no full power
WORD_S = 7200.0          # the maintainer's word for tuning carriers stands this long: a saved command's runs out
TRIES, TRIES_S = 3, 3600.0       # tuning carriers on a band in an hour, matched or not, all scripts together
TRIES_FILE = "tune-tries.tsv"    # band, time, who: a line on the disk before each carrier


def limit(watts, since):
    """The SWR that ends a key-up `since` s after TX came on, at these shown watts; watts not known are taken for enough."""
    if since < RISE_S:
        return RISE_MOST
    return MOST if watts is not None and watts < MIN_W else GO


def over(swr, watts, since):
    """The limit this reading is at or over, or None; no number is over, no reading (None) is not judged here."""
    if swr is None:
        return None
    most = limit(watts, since)
    return None if swr < most else most


class KeyUp:
    """The SWR readings of one key-up; reading() is its highest from RISE_S on at MIN_W or more, or None."""

    def __init__(self):
        self.first = self.last = self.top = None
        self.watts = 0.0                 # the lowest of the readings that count

    def take(self, swr, watts, since):
        if swr is None or watts is None or since < RISE_S or not watts >= MIN_W:
            return
        swr = swr if swr >= 1.0 else math.inf        # under 1 or no number: never a good one
        self.watts = watts if self.first is None else min(self.watts, watts)
        self.first = since if self.first is None else self.first
        self.last, self.top = since, swr if self.top is None else max(self.top, swr)

    def reading(self):
        return self.top if self.first is not None and self.last - self.first >= SPAN_S else None


def no_go(read, hz, now):
    """Why `read` ({"swr", "watts", "hz", "t"}, or None) lets no key-up at hz go now, or None when it does. The same frequency,
    not only the same band: an antenna's SWR changes across one."""
    if not read:
        return "no SWR reading of a test key-up"
    if read["hz"] != hz:
        return f"the SWR was read at {read['hz']} Hz, not {hz}"
    if not 0 <= now - read["t"] <= GOOD_S:
        return f"the SWR was read {now - read['t']:.0f} s ago, not in the last {GOOD_S:.0f} s"
    if not read["watts"] >= MIN_W:
        return f"the SWR was read at {read['watts']:.1f} W, under {MIN_W:g} W"
    if not 1.0 <= read["swr"] < GO:
        return f"SWR {read['swr']:.2f}, not under {GO:g}"
    return None


def word(said, now):
    """Why --owner-said-tune's value lets no tuning carrier go, or None: the UTC time of the maintainer's word, WORD_S old at most."""
    if not said:
        return "no tuning carrier: --owner-said-tune is given only when the maintainer has said so"
    try:
        at = calendar.timegm(time.strptime(said, "%Y-%m-%dT%H:%MZ"))
    except ValueError:
        return f"no tuning carrier: --owner-said-tune {said} is no UTC time as 2026-01-31T18:05Z"
    if not 0 <= now - at <= WORD_S:
        return f"no tuning carrier: the maintainer's word of {said} is not from the last {WORD_S / 3600:g} h"
    return None


def tries(path, band, now):
    """How many tuning carriers the band had in the last hour. A line that is no carrier, or a file that can't be read, raises:
    then no carrier is keyed."""
    try:
        with open(path) as f:
            rows = [x.rstrip("\n").split("\t") for x in f if x.strip()]
    except FileNotFoundError:
        return 0
    if any(len(x) not in (2, 3) or len(x) == 3 and not re.fullmatch(r"[a-z][a-z0-9_-]*", x[2]) for x in rows):
        raise ValueError(f"{path} has a line that is no carrier")
    return sum(1 for x in rows if x[0] == band and not now - float(x[1]) >= TRIES_S)


def note_try(path, band, now, who):
    """One more carrier, on the disk before it is keyed; one the radio then refuses still counts."""
    with open(path, "a") as f:
        f.write(f"{band}\t{now:.0f}\t{who}\n")
        f.flush()
        os.fsync(f.fileno())
