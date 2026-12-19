/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host command: WAV files of the radio's APRS sends at each FX.25 ON SEND
 * setting (off, 16, 32 and 64 check bytes), built by the firmware's own
 * fx25_tx_build and hdlc_tx_build and modulated by its afsk_mod at 1200 Bd,
 * 48 kHz, 16-bit mono, for Dire Wolf's atest:
 *   make -C firmware fx25-wav OUT=<folder>
 *   atest <folder>/openpmr-fx25-16.wav     (and the others)
 * Each file holds FRAMES status frames from N0CALL of growing length, half a
 * second apart; a frame no block holds goes as plain AX.25, as on the radio.
 */
#include "../packet/afsk.h"
#include "../packet/ax25.h"
#include "../packet/fx25.h"

#include <stdio.h>
#include <string.h>

#define FS      48000u
#define PRE     40u         /* the radio's beacon flags (APRS_PRE, APRS_TAIL) */
#define TAIL    3u
#define FRAMES  20u
#define GAP     (FS / 2u)

static uint8_t lv[(HDLC_TX_BITS(AX25_FRAME_MAX, PRE, TAIL) + 7u) / 8u];
static float buf[4096];
static unsigned long samples;

static void put16(FILE *o, unsigned v) { fputc((int)(v & 255u), o); fputc((int)((v >> 8) & 255u), o); }
static void put32(FILE *o, unsigned long v) { put16(o, (unsigned)(v & 0xFFFFu)); put16(o, (unsigned)(v >> 16)); }

static void header(FILE *o, unsigned long n)
{
    fwrite("RIFF", 1, 4, o); put32(o, 36u + n * 2u); fwrite("WAVEfmt ", 1, 8, o);
    put32(o, 16); put16(o, 1); put16(o, 1); put32(o, FS); put32(o, FS * 2u); put16(o, 2); put16(o, 16);
    fwrite("data", 1, 4, o); put32(o, n * 2u);
}

static void sample(FILE *o, float v)
{
    float s = v * 16000.0f;
    if (s > 32767.0f) s = 32767.0f;
    if (s < -32768.0f) s = -32768.0f;
    put16(o, (unsigned)(int)s & 0xFFFFu);
    samples++;
}

int main(int argc, char **argv)
{
    _Static_assert(sizeof lv * 8u >= FX25_TX_BITS(PRE, TAIL), "lv holds an FX.25 send");
    if (argc != 2) { fprintf(stderr, "usage: %s FOLDER\n", argv[0]); return 2; }
    static const char *const names[4] = { "plain", "fx25-16", "fx25-32", "fx25-64" };
    for (unsigned s = 0; s < 4u; s++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/openpmr-%s.wav", argv[1], names[s]);
        FILE *o = fopen(path, "wb");
        if (!o) { perror(path); return 1; }
        samples = 0;
        header(o, 0);
        unsigned fx = 0;
        unsigned long bits = 0;
        for (unsigned i = 0; i < FRAMES; i++) {
            struct ax25_frame fr;
            memset(&fr, 0, sizeof fr);
            ax25_addr_parse("APZ171", 6, &fr.dest);
            ax25_addr_parse("N0CALL-9", 8, &fr.src);
            ax25_addr_parse("WIDE1-1", 7, &fr.digi[0]);
            fr.ndigi = 1;
            fr.control = AX25_CTL_UI;
            fr.pid = AX25_PID_NONE;
            fr.has_pid = true;
            int k = snprintf((char *)fr.info, sizeof fr.info, ">OpenPMR FX.25 test %u", i + 1u);
            size_t want = 24u + (size_t)i * 10u;             /* 24 to 214 info bytes */
            while ((size_t)k < want && (size_t)k < sizeof fr.info) { fr.info[k] = (uint8_t)('a' + k % 26); k++; }
            fr.info_len = (uint16_t)k;
            uint8_t f[AX25_FRAME_MAX];
            const size_t n = ax25_encode(&fr, f, sizeof f);
            if (n == 0) { fprintf(stderr, "frame %u: no encode\n", i); return 1; }
            size_t nb = s ? fx25_tx_build(f, n, 8u << s, PRE, TAIL, lv, sizeof lv * 8u) : 0;
            if (nb) fx++;
            else nb = hdlc_tx_build(f, n, PRE, TAIL, lv, sizeof lv * 8u);
            bits += nb;
            struct afsk_cfg c;
            struct afsk_mod m;
            afsk_cfg_bell202(&c, (float)FS);
            if (nb == 0 || !afsk_mod_init(&m, &c, 1.0f)) { fprintf(stderr, "frame %u: no build\n", i); return 1; }
            afsk_mod_start(&m, lv, nb);
            const unsigned long cap = (unsigned long)nb * (FS / 1200u) + FS;
            unsigned long done = 0;
            for (size_t got; done < cap && (got = afsk_mod_render(&m, buf, sizeof buf / sizeof buf[0])) > 0; done += got)
                for (size_t j = 0; j < got; j++) sample(o, buf[j]);
            if (done >= cap) { fprintf(stderr, "frame %u: the modulator did not end\n", i); return 1; }
            for (unsigned j = 0; j < GAP; j++) sample(o, 0.0f);
        }
        fseek(o, 0, SEEK_SET);
        header(o, samples);
        if (fclose(o) != 0) { perror(path); return 1; }
        printf("%s: %u frames, %u as FX.25, %lu bits, %.1f s of signal\n", path, FRAMES, fx, bits, bits / 1200.0);
    }
    return 0;
}
