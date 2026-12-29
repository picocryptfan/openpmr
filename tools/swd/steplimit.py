"""The most forward power a key-up may show at a power step before a test tool ends it.

From docs/reports/power-steps-16dec.md (FM carrier, 16 Dec 2026): for each band, the owner's meter and the radio's own
uncorrected forward watts at steps 1-25. A tool compares both: an image's record holds the uncorrected watts (its
meter scale taken out), and an image with the counts curve shows watts near the owner's meter. Twice the reading plus
a margin is allowed, so step 1 stays well under what the tuner's lowest steps (8 to 14) read. A step not measured
takes the next measured step's; a band not measured, V/UHF too, takes the highest of the five for that step.
"""

RAW_MARGIN_W, SHOWN_MARGIN_W, TIMES = 0.10, 1.0, 2.0
TEST_W = 6.0                     # test_step: under swr_rule's SHORT_MOST_W with room for another day's reading
STEPS = 25                       # measured; steps 26-30 take step 25's
BANDS = (("160 m", 1800000, 2000000), ("80 m", 3500000, 4000000), ("40 m", 7000000, 7300000),
         ("20 m", 14000000, 14350000), ("17 m", 18068000, 18168000))
_ = None
OWNER_W = {
    "160 m": (0, _, 0.4, _, 1.3, 2.1, 3.6, 5.2, 6.7, 8.3, 11, 12, 13, 14, 15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18),
    "80 m": (0, _, 0.1, _, 0.5, 0.8, 1.7, 3.3, 5, 7.1, 9.2, 11, 13, 15, 17, 19, 20, 22, 23, 23, 24, 24, 25, 25, 25),
    "40 m": (0, 0, 0, 0, 0, 0, 0.1, 0.3, 0.5, 0.7, 1.2, 1.8, 3.3, 4.3, 5.5, 6.8, 8.8, 11, 13, 16, 17, 20, 21, 22, 23),
    "20 m": (0, _, 0, _, 0, 0, 0, 0, 0.2, 0.5, 1.1, 2, 3.6, 5.4, 9.1, 12, 14, 16, 18, 19, 20, 20, 21, 21, 22),
    "17 m": (0, _, 0, _, 0, 0, 0, 0, 0.3, 0.7, 1.8, 3.6, 6.3, 9.4, 12, 15, 16, 18, 19, 20, 20, 22, 23, 23, 23)}
RAW_W = {
    "160 m": (.01, _, .01, _, .11, .16, .23, .32, .42, .51, .64, .72, .79, .83, .87, .89, .91, .92, .94, .94, .96, .99,
              .99, 1.00, 1.02),
    "80 m": (.01, _, .01, _, .01, .08, .14, .22, .32, .45, .55, .66, .77, .88, .97, 1.06, 1.16, 1.22, 1.26, 1.29, 1.34,
             1.36, 1.37, 1.39, 1.40),
    "40 m": (.01, .01, .01, .01, .01, .01, .01, .01, .05, .07, .10, .15, .22, .29, .36, .44, .54, .65, .78, .94, 1.03,
             1.10, 1.17, 1.25, 1.30),
    "20 m": (.01, _, .01, _, .01, .01, .01, .01, .01, .05, .09, .15, .23, .34, .54, .70, .82, .93, 1.01, 1.07, 1.12,
             1.13, 1.15, 1.19, 1.20),
    "17 m": (.01, _, .01, _, .01, .01, .01, .01, .01, .07, .14, .24, .40, .54, .71, .83, .94, .99, 1.05, 1.10, 1.12,
             1.16, 1.17, 1.19, 1.20)}


def _at(row, step):
    return next(w for w in row[min(step, STEPS) - 1:] if w is not None)


def limits(hz, step):
    """(uncorrected watts, shown watts, whose readings) a key-up at this step may show; ValueError with no such step."""
    if not 1 <= step <= 30:
        raise ValueError(f"no power step {step}")
    name = next((n for n, lo, hi in BANDS if lo <= hz <= hi), None)
    names = [name] if name else [n for n, _lo, _hi in BANDS]
    raw, own = (max(_at(t[n], step) for n in names) for t in (RAW_W, OWNER_W))
    return (TIMES * raw + RAW_MARGIN_W, TIMES * own + SHOWN_MARGIN_W,
            name or "the highest of the bands measured, this one is not")


def test_step(hz):
    """The highest step a key-up may use before its SWR has been read: up to it the owner's meter read under TEST_W."""
    names = [n for n, lo, hi in BANDS if lo <= hz <= hi] or [n for n, _lo, _hi in BANDS]
    return max(s for s in range(1, STEPS + 1) if all(_at(OWNER_W[n], s) < TEST_W for n in names))


def over(hz, step, peak_mw=None, scale=0, shown_w=None):
    """Why this key-up shows more forward power than its step may, or None. peak_mw and scale: pmr171_txlast's peak
    forward and its meter scale in percent (0: none read yet); shown_w: the live forward watts. NaN is over."""
    raw_max, shown_max, who = limits(hz, step)
    raw = None if peak_mw is None else peak_mw / 1000 * 100 / (scale or 100)
    for what, w, most in (("the record's peak forward", raw, raw_max), ("forward now", shown_w, shown_max)):
        if w is not None and not w <= most:
            return f"more power than step {step} asks: {what} {w:.2f} W, at most {most:.2f} W ({who})"
    return None
