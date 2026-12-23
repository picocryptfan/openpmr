# SPDX-License-Identifier: GPL-3.0-or-later
"""The channel for the decoder comparisons: seeded noise (SNR in 2500 Hz), HF fading, clock error, the radio's FM path."""
import subprocess, wave
import numpy as np
from scipy import fft, signal

SNR_BW = 2500.0
PEAK = 0.5              # the loudest sample after scaling, of full scale


def read_wav(path):
    with wave.open(path) as w:
        a = np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').astype(np.float32) / 32768
        return a.reshape(-1, w.getnchannels())[:, 0], w.getframerate()


def s16(x):
    p = float(np.max(np.abs(x))) or 1.0
    return (x * (PEAK * 32767 / p)).astype('<i2')


def write_wav(path, x, fs, chans=1):
    y = s16(x)
    if chans == 2:
        y = np.repeat(y, 2)
    with wave.open(path, 'wb') as w:
        w.setnchannels(chans); w.setsampwidth(2); w.setframerate(int(fs)); w.writeframes(y.tobytes())


def power(x):
    """mean power while the signal is on"""
    on = np.convolve(np.abs(x), np.ones(256) / 256, 'same') > 0.02 * np.max(np.abs(x))
    return float(np.mean(x[on].astype(np.float64) ** 2))


def noise(x, fs, snr, rng, p=None):
    """white noise to fs/2 at snr dB in 2500 Hz against the signal's power while it is on"""
    p = power(x) if p is None else p
    sigma = np.sqrt(p / 10 ** (snr / 10) * (fs / 2) / SNR_BW)
    return x + rng.standard_normal(len(x), dtype=np.float32) * np.float32(sigma)


def clock(x, ppm):
    """the sender's sound clock fast by ppm"""
    t = np.arange(0, len(x) - 2, 1 + ppm * 1e-6)
    i = t.astype(np.int64); f = (t - i).astype(np.float32)
    if ppm == 0:
        return x
    y = signal.resample_poly(x, 4, 1).astype(np.float32)     # linear steps on 4 times the rate
    t = t * 4; i = np.minimum(t.astype(np.int64), len(y) - 2); f = (t - i).astype(np.float32)
    return y[i] * (1 - f) + y[i + 1] * f


def shift(x, fs, hz):
    """a tuning error"""
    n = fft.next_fast_len(len(x))
    a = signal.hilbert(x.astype(np.float64), n)[:len(x)]
    return np.real(a * np.exp(2j * np.pi * hz * np.arange(len(x)) / fs)).astype(np.float32)


def fader(n, fs, doppler, rng):
    """a complex Gaussian gain of unit mean power, its spectrum a Gaussian of 2 sigma = doppler Hz"""
    r = max(16.0, 16 * doppler); m = int(n / fs * r) + 64
    f = np.fft.fftfreq(m, 1 / r)
    h = np.exp(-f ** 2 / (4 * (doppler / 2) ** 2))
    g = np.fft.ifft(np.fft.fft(rng.standard_normal(m) + 1j * rng.standard_normal(m)) * h)
    g /= np.sqrt(np.mean(np.abs(g) ** 2))
    t = np.arange(n) * (r / fs)
    return np.interp(t, np.arange(m), g.real) + 1j * np.interp(t, np.arange(m), g.imag)


def watterson(x, fs, doppler, ms, rng):
    """two equal paths ms apart, each fading by itself; the mean power is kept"""
    a = signal.hilbert(x.astype(np.float64), fft.next_fast_len(len(x)))[:len(x)]
    d = int(ms * fs / 1000)
    b = np.concatenate([np.zeros(d, complex), a[:len(a) - d]])
    y = a * fader(len(a), fs, doppler, rng) + b * fader(len(a), fs, doppler, rng)
    return (np.real(y) / np.sqrt(2)).astype(np.float32)


def tilt(x, fs, db):
    """1200 Hz as it is, 2200 Hz up by db, a straight line in dB over log f between 300 and 4000 Hz"""
    n = fft.next_fast_len(len(x), real=True)
    f = np.clip(np.fft.rfftfreq(n, 1 / fs), 300, 4000)
    return np.fft.irfft(np.fft.rfft(x, n) * 10 ** (db / 20 * np.log2(f / 1200) / np.log2(2200 / 1200)), n)[:len(x)].astype(np.float32)


def fm(x, fs, cnr, rng, dev=3000.0, preemph=True, doppler=0.0):
    """on air as FM and back through the radio's demodulator (AudioDriver_DemodFM at 48 kHz: the discriminator, its
    de-emphasis pole 0.05 and high pass 0.96). cnr: the carrier over the noise in 10 kHz; a 12 kHz wide receive filter."""
    if preemph:
        n = fft.next_fast_len(len(x), real=True)
        f = np.fft.rfftfreq(n, 1 / fs)
        x = np.fft.irfft(np.fft.rfft(x, n) * np.minimum(f, 3000) / 1700, n)[:len(x)]
    ph = 2 * np.pi * np.cumsum(x * (dev / np.max(np.abs(x)))) / fs
    z = np.exp(1j * ph)
    if doppler:
        z = z * fader(len(z), fs, doppler, rng)
    s = np.sqrt(fs / 10000 / 10 ** (cnr / 10) / 2)
    z = z + s * (rng.standard_normal(len(z)) + 1j * rng.standard_normal(len(z)))
    z = signal.oaconvolve(z, signal.firwin(129, 6000, fs=fs), 'same')
    a = np.angle(z[1:] * np.conj(z[:-1]))
    a = signal.lfilter([0.05], [1, -0.95], a)
    return signal.lfilter([0.96, -0.96], [1, -0.96], a).astype(np.float32)


def run(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, **kw).stdout


def half(levels, got, n):
    """the level where half are right, between two steps; None when the levels don't span it"""
    p = [g / n for g in got]
    for i in range(1, len(p)):
        if p[i - 1] < 0.5 <= p[i]:
            return levels[i - 1] + (levels[i] - levels[i - 1]) * (0.5 - p[i - 1]) / (p[i] - p[i - 1])
    return None


def show(h):
    return '%.1f' % h if h is not None else 'none'
