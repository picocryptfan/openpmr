"""Test signals and the channel, all seeded. 12 kHz float arrays."""
import re
import numpy as np
from scipy import signal as ss
from scipy.interpolate import CubicSpline
FS = 12000
WORDS = ("the radio here is running fine today with ten watts into a long wire up about thirty feet and the band seems open "
         "to the west name is sam from halifax weather cold rain wind north qth near lake good copy thanks for call best wishes "
         "please repeat your report rst antenna dipole beam vertical power key paddle old new nice signal strong fading back over").split()

def text(n, seed, figs=0.15):
    """n characters or a little more: words, numbers and made-up call signs, upper case."""
    r = np.random.default_rng(seed); out = []; k = 0
    while k < n:
        u = r.random()
        if u < figs / 3: w = "%s%d%s" % (r.choice(["VE", "W", "K", "G", "DL"]), r.integers(10), "".join(r.choice(list("ABCDEFGHJKLMNPQRSTUVWXYZ"), 3)))
        elif u < figs: w = str(r.choice([599, 5, 73, 100, 1430, 24, 7030, 88, 12]))
        else: w = str(r.choice(WORDS)).upper()
        out.append(w); k += len(w) + 1
    return " ".join(out)

MORSE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", (".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- .-- -..- -.-- --.. "
    "----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----.").split()))

def cw(txt, wpm, jit=0.0, weight=0.0, wpm2=None, period=30.0, pitch=750.0, seed=1):
    """Keyed CW, 5 ms edges, peak 1. jit: each mark and gap longer or shorter by a normal draw of this share (cut at 2.5 sd);
    weight: marks longer and the gaps after them shorter by this share of a dit; wpm2: the speed swings between wpm and wpm2
    every period seconds."""
    r = np.random.default_rng(seed); ev = []; t = 0.5
    def unit():
        if wpm2 is None: return 1.2 / wpm
        return 1.2 / (wpm + (wpm2 - wpm) * 0.5 * (1 - np.cos(2 * np.pi * t / period)))
    j = lambda: 1.0 + jit * float(np.clip(r.standard_normal(), -2.5, 2.5)) if jit else 1.0
    gap = 0.0
    for word in txt.split():
        for c in word:
            for e in MORSE[c]:
                t += gap; u = unit(); d = u * (3 if e == "-" else 1) * j() + weight * u
                ev.append((t, t + d)); t += d; gap = u * j() - weight * u
            gap = 3 * unit() * j() - weight * unit()
        gap = 7 * unit() * j() - weight * unit()
    x = np.zeros(int((t + 1.0) * FS), np.float32)
    for a, b in ev: x[int(a * FS):int(b * FS)] = 1.0
    h = np.hanning(int(0.005 * FS) + 2); x = ss.oaconvolve(x, h / h.sum(), mode="same")
    return x * np.cos(2 * np.pi * pitch * np.arange(len(x)) / FS)

LT = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0"; FG = "\0" "3\n- \a87\r$4',!:(5\")2#6019?&\0./;\0"
def rtty(txt, centre=1000.0, baud=45.45, shift=170.0):
    """Ours, for a check: mark the higher tone, 1.5 stop bits, a shift again after each space."""
    bits = [(1, 20.0)]; figs = False
    def put(code): bits.extend([(0, 1)] + [((code >> k) & 1, 1) for k in range(5)] + [(1, 1.5)])
    for c in txt:
        if c != " ":
            f = c not in LT
            if f != figs: put(27 if f else 31); figs = f
        put(4 if c == " " else (FG if figs else LT).index(c))
        if c == " ": figs = False
    bits.append((1, 20.0)); t = np.cumsum([0] + [b[1] for b in bits]) / baud
    f = np.empty(int(t[-1] * FS))
    for (b, _), a, z in zip(bits, t[:-1], t[1:]): f[int(a * FS):int(z * FS)] = centre + (0.5 if b else -0.5) * shift
    return np.cos(2 * np.pi * np.cumsum(f) / FS)

def psk31(txt, hz=500.0, vari="/w/bin/varicode.inc", baud=31.25):
    v = [int(s, 0) for s in re.findall(r"0x[0-9a-fA-F]+|\b\d+\b", re.sub(r"/\*.*?\*/|//.*", "", open(vari).read(), flags=re.S))]
    b = "0" * 64 + "".join(bin(v[ord(c)])[2:] + "00" for c in txt) + "1" * 32
    s = np.cumprod([1] + [1 if c == "1" else -1 for c in b]).astype(float); n = int(FS / baud)
    w = 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)
    x = np.concatenate([s[k] * (1 - w) + s[k + 1] * w for k in range(len(s) - 1)])
    return x * np.cos(2 * np.pi * hz * np.arange(len(x)) / FS)

def shift(x, hz): return np.real(ss.hilbert(np.pad(x, (0, (1 << int(np.ceil(np.log2(len(x))))) - len(x))))[:len(x)] * np.exp(2j * np.pi * hz * np.arange(len(x)) / FS))
def clock(x, ppm):
    """The sender's clock fast by ppm."""
    t = np.arange(int(len(x) / (1 + ppm * 1e-6)) - 4) * (1 + ppm * 1e-6)
    up = ss.resample_poly(x, 4, 1); return CubicSpline(np.arange(len(up)), up)(t * 4)
def fade(x, seed, doppler=0.5, delay=0.001):
    """Watterson, two paths of equal power, Gaussian Doppler (doppler = 2 sigma), the mean power kept over the run."""
    r = np.random.default_rng(seed); a = ss.hilbert(np.pad(x, (0, (1 << int(np.ceil(np.log2(len(x))))) - len(x))))[:len(x)]
    fs = 50.0; n = int(len(x) / FS * fs) + 60; t = np.arange(len(x)) / FS * fs + 25; y = 0
    s = doppler / 2; k = np.arange(-400, 401) / fs; h = np.exp(-4 * (np.pi * s * k) ** 2)
    p = 0
    for i in range(2):
        g = ss.oaconvolve(r.standard_normal(n + 800) + 1j * r.standard_normal(n + 800), h, mode="valid")
        g /= np.sqrt(np.mean(np.abs(g) ** 2)); q = np.interp(t, np.arange(len(g)), g.real) + 1j * np.interp(t, np.arange(len(g)), g.imag)
        d = int(round(i * delay * FS)); y = y + q * np.concatenate([np.zeros(d), a[:len(a) - d]]) / np.sqrt(2); p += np.mean(np.abs(q) ** 2) / 2
    return np.real(y) / np.sqrt(p)

SSB = ss.firwin(601, [200, 3000], pass_zero=False, fs=FS)
def audio(x, power, snr, seed, lead=3.0, tail=3.0):
    """x in white noise, snr dB in 2500 Hz against power (the signal's), 200-3000 Hz as an SSB receiver passes it, rms near 0.1.
    snr None: no noise to speak of (60 dB)."""
    r = np.random.default_rng(seed); x = np.concatenate([np.zeros(int(lead * FS)), x, np.zeros(int(tail * FS))])
    s = np.sqrt(power / 10 ** ((60 if snr is None else snr) / 10) / 2500 * FS / 2)
    y = ss.oaconvolve(x + s * r.standard_normal(len(x)), SSB, mode="same")
    return (y * 0.1 / np.sqrt(np.mean(y ** 2))).astype(np.float32)
def noise(seconds, seed): return audio(np.zeros(int(seconds * FS)), 1.0, 0.0, seed)
def write(base, y, rate):
    y.tofile(base + ".12000.f32")
    if rate != FS:
        g = np.gcd(rate, FS); ss.resample_poly(y, rate // g, FS // g).astype(np.float32).tofile("%s.%d.f32" % (base, rate))
