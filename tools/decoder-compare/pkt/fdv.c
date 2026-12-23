/* SPDX-License-Identifier: GPL-3.0-or-later
 * codec2's FreeDV test frames, built twice: against the radio's copy (uhsdr/.../drivers/freedv) and Debian's codec2 1.2.
 * fdv tx <1600|700D> <seconds>: 8 kHz 16-bit test frames on stdout.
 * fdv rx <1600|700D>: reads them, prints "bits errors codedbits codederrors sync% snr" (the first 2 s aren't counted).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DEBIAN
#include <codec2/freedv_api.h>
#else
#include "freedv_api.h"
#endif

int main(int argc, char **argv)
{
    static short in[16384], out[16384];
    if (argc < 3) return 2;
    struct freedv *f = freedv_open(strcmp(argv[2], "1600") ? FREEDV_MODE_700D : FREEDV_MODE_1600);
    if (!f) return 2;
    freedv_set_test_frames(f, 1);
    if (!strcmp(argv[1], "tx")) {
        const int nsp = freedv_get_n_speech_samples(f), nnom = freedv_get_n_nom_modem_samples(f);
        freedv_set_tx_bpf(f, 0);
        for (long n = 0; n < atol(argv[3]) * 8000L; n += nnom) {
            memset(in, 0, (size_t)nsp * 2);
            freedv_tx(f, out, in);
            fwrite(out, 2, (size_t)nnom, stdout);
        }
        return 0;
    }
    long pos = 0, sync = 0, all = 0; double s = 0; int counting = 0;
    for (;;) {
        const size_t nin = (size_t)freedv_nin(f);
        if (fread(in, 2, nin, stdin) != nin) break;
        if (!counting && pos >= 16000) {
            counting = 1;
            freedv_set_total_bits(f, 0); freedv_set_total_bit_errors(f, 0);
            freedv_set_total_bits_coded(f, 0); freedv_set_total_bit_errors_coded(f, 0);
        }
        freedv_rx(f, out, in);
        int sy = 0; float e = 0;
        freedv_get_modem_stats(f, &sy, &e);
        if (counting) { all++; if (sy) { sync++; s += (double)e; } }
        pos += (long)nin;
    }
    printf("%d %d %d %d %.1f %.1f\n", freedv_get_total_bits(f), freedv_get_total_bit_errors(f),
           freedv_get_total_bits_coded(f), freedv_get_total_bit_errors_coded(f), 100.0 * (double)sync / (double)(all ? all : 1), sync ? s / (double)sync : -99.0);
    return 0;
}
