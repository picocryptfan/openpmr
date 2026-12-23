/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8Call's own decoder (third_party/js8call JS8.cpp, included whole) over a recording, no GUI: the reference
 * tools/js8/rx_truth.py measures ours against. Host only; needs Qt 6 Core, FFTW and Boost's headers.
 *   rx_ref FILE.wav T0_MS SUBS SHIFT_MS REVERSE [F_LO F_HI]
 * T0_MS: UTC of the first sample; SUBS: letters of N F T S U; SHIFT_MS moves the slot grid (a station whose clock is
 * off by more than JS8Call searches); REVERSE 1 plays the file backwards, where no true frame can be: the false rate.
 * A line a decode: submode, slot number, SNR, DT ms, Hz, flag bits, the 12 characters as sent. */
#include "JS8.cpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct dec_data dec_data;
std::mutex fftw_mutex;

static std::vector<std::int16_t> pcm;

template <class M> static void run(char name, long period_ms, long long t0, long shift, int lo, int hi)
{
    static_assert(M::NMAX <= JS8_RX_SAMPLE_SIZE);
    auto d = std::make_unique<DecodeMode<M>>();
    auto &x = dec_data;
    std::memset(&x, 0, sizeof x);
    x.params.nfqso = 1500;
    x.params.nfa = lo;
    x.params.nfb = hi;
    long long const step = period_ms * 12LL;
    long long slot = (t0 - shift) / period_ms;
    for (;; ++slot) {
        long long const at = (slot * period_ms + shift - t0) * 12;     /* the slot's first sample in the file */
        if (at + step > (long long)pcm.size()) break;
        if (at < 0) continue;
        std::memset(x.d2, 0, sizeof x.d2);
        std::copy(pcm.begin() + at, pcm.begin() + at + std::min<long long>(step, M::NMAX), x.d2);
        (*d)(x, 0, M::NMAX, [&](JS8::Event::Variant const &v) {
            if (auto const *e = std::get_if<JS8::Event::Decoded>(&v))
                std::printf("%c\t%lld\t%d\t%ld\t%.1f\t%d\t%s\n", name, slot, e->snr, std::lround(e->xdt * 1000.0f) + shift, e->frequency, e->type, e->data.c_str());
        });
    }
}

int main(int c, char **v)
{
    if (c < 6) return 2;
    FILE *f = std::fopen(v[1], "rb");
    if (!f) return 1;
    std::fseek(f, 44, SEEK_SET);
    std::int16_t b[4096];
    for (std::size_t n; (n = std::fread(b, 2, 4096, f)) > 0;) pcm.insert(pcm.end(), b, b + n);
    std::fclose(f);
    if (std::atoi(v[5])) std::reverse(pcm.begin(), pcm.end());
    long long const t0 = std::atoll(v[2]);
    long const sh = std::atol(v[4]);
    int const lo = c > 7 ? std::atoi(v[6]) : 200, hi = c > 7 ? std::atoi(v[7]) : 3000;
    if (std::strchr(v[3], 'N')) run<ModeA>('N', 15000, t0, sh, lo, hi);
    if (std::strchr(v[3], 'F')) run<ModeB>('F', 10000, t0, sh, lo, hi);
    if (std::strchr(v[3], 'T')) run<ModeC>('T',  6000, t0, sh, lo, hi);
    if (std::strchr(v[3], 'S')) run<ModeE>('S', 30000, t0, sh, lo, hi);
    if (std::strchr(v[3], 'U')) run<ModeI>('U',  4000, t0, sh, lo, hi);
    return 0;
}
