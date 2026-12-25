/* SPDX-License-Identifier: GPL-3.0-or-later
 * codec2's own FreeDV (third_party/codec2, unmodified) as the other station of test_fdvair: what freedv_tx and freedv_rx,
 * its programs, call. The Makefile keeps only c2_send and c2_read visible, since our copy has the same names. */
#include <stdlib.h>
#include <string.h>
#include "freedv_api.h"
#include "fdvair.h"

static char next(void *u) { static const char t[] = "OTHER STATION "; static unsigned i; (void)u; return t[i++ % (sizeof t - 1)]; }
static void got(void *u, char c) { (void)u; (void)c; }

static struct freedv *start(int mode)
{
    struct freedv *f = freedv_open(mode);
    if (!f) abort();
    freedv_set_test_frames(f, 1);
    freedv_set_squelch_en(f, 0);
    freedv_set_callback_txt(f, got, next, NULL);
    return f;
}

long c2_send(int mode, short *out, long n)
{
    struct freedv *f = start(mode);
    const int m = freedv_get_n_nom_modem_samples(f);
    short *sp = calloc((size_t)freedv_get_n_speech_samples(f), sizeof *sp);
    long k = 0;
    if (!sp) abort();
    for (; k + m <= n; k += m) freedv_tx(f, out + k, sp);
    free(sp);
    freedv_close(f);
    return k;
}

void c2_read(int mode, short *in, long n, int *bits, int *wrong)
{
    struct freedv *f = start(mode);
    short *sp = calloc((size_t)freedv_get_n_max_modem_samples(f) + (size_t)freedv_get_n_speech_samples(f), 2 * sizeof *sp);
    bool counts = false;
    if (!sp) abort();
    for (long k = 0; k + freedv_nin(f) <= n;) {
        const int nin = freedv_nin(f);
        /* the first second isn't counted, as test_fdv: 1600's test frame counter starts anywhere */
        if (!counts && k >= 8000) { counts = true; freedv_set_total_bits(f, 0); freedv_set_total_bit_errors(f, 0); }
        (void)freedv_rx(f, sp, in + k);
        k += nin;
    }
    *bits = freedv_get_total_bits(f);
    *wrong = freedv_get_total_bit_errors(f);
    free(sp);
    freedv_close(f);
}
